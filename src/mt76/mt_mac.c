/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * mt_mac.c - MT7921 back end: scan, the firmware objects of a join, transmit, receive and keys (Linux mt76:
 * mt7921/main.c, mt7921/mcu.c, mt76_connac_mcu.c, mt76_connac_mac.c, mt7921/mac.c).
 *
 * Objects, as mt7921 + mac80211 create them for a station:
 *   DEV_INFO (own MAC, omac 0) and BSS_INFO (bss 0)          at bring-up  (add_interface)
 *   STA_REC for the AP, wcid 1, state NONE                    join_prepare (sta_add)
 *   ROC JOIN on the AP's channel, held until the pairwise key  join_prepare (mgd_prepare_tx)
 *   BSS_INFO connected + QBSS + RLM, STA_REC ASSOC,            join_complete (sta_event ASSOC,
 *   STA_REC for our own BSS entry (wcid 19, sta = NULL)                       bss_info_changed ASSOC)
 *   STA_REC KEY_V2 on wcid 1 (pairwise) / wcid 19 (group)     key_set
 * Frames leave on TX ring 0 in the connac2 "cut-through" format: TXD (32 bytes) + hw TXP (32 bytes) in the DMA
 * descriptor, the 802.11 frame behind them in the same slot, referenced by the TXP.
 */
#include "drv.h"
#include "mt.h"

USHORT g_roc_held;
USHORT g_rxs[2][6];                                 /* RX security counters, see mt_rx_frame               */
ULONG  g_rxs_d1[4];
UCHAR  g_rxs_fc[4], g_rxs_a[4][18];
USHORT g_rxs_n;
UCHAR  g_rxba = 1;                                   /* receive block-ack sessions ('echo rxba 0|1')        */
UCHAR  g_act[4][6];                                  /* the last 4 action frames from our AP: first 6 body bytes */
USHORT g_act_n;
USHORT g_rxm[2][6], g_rxbw[4], g_rx2ss, g_txm[6], g_txbw[4], g_tx2ss;
ULONG  g_tp_cur, g_tp_max, g_tp_t;                   /* unicast data bytes from our AP: this second, best second */                                  /* data from our AP by rx mode: CCK OFDM HT-MF HT-GF VHT+ */
USHORT g_tim_bcn, g_tim_set, g_tim_null, g_tim_last, g_echo;   /* our AP's beacons: all, TIM bit of our AID set; null frames sent */
static ULONG g_tim_t;
static UCHAR  g_roc_token;
static net_t *g_mnet;
#define TXF_FIXED    0x0100                         /* basic rate (management, EAPOL)                       */
static UCHAR g_gtk[16], g_gtk_idx, g_gtk_ok;      /* the last group key: the IGTK command repeats it      */
static int tx0(UCHAR FAR *hdr, USHORT hlen, UCHAR FAR *body, USHORT blen, USHORT flags, UCHAR wcid);                               /* the AP of the current join                         */
static USHORT g_txlk;
UCHAR  g_txba = 1;                                   /* transmit block-ack sessions ('echo txba 0|1')        */
static UCHAR  g_txagg_on;                           /* TID 0 session with the AP is up                     */
static USHORT g_qsn;                                /* next sequence number of our QoS data, TID 0         */
USHORT g_txagg_n;
static UCHAR  g_pid = 2;                            /* TX status packet ids 3..63 (MT_PACKET_ID_FIRST = 3)  */
UCHAR  g_txs_last, g_eapol_pid;                       /* pid of the last TX status; of the last EAPOL frame  */
UCHAR  g_ev_c[16];                                   /* handshake log: event, value, ms                     */
USHORT g_ev_v[16], g_ev_n, g_key_wait;
ULONG  g_ev_t[16];
UCHAR  g_pidfc[64];                                 /* frame control byte of the frame sent with that pid  */
UCHAR  g_txs_fc[8], g_txs_err[8];                   /* the last 8 TX status reports                        */
USHORT g_txs_n;
USHORT g_txs_dok, g_txs_dbad, g_txs_mok, g_txs_mbad;  /* data / other frames: ACKed, not ACKed            */
USHORT g_txe_state, g_txe_len, g_txe_lock;          /* tx0 refusals: not running, too long, busy           */

USHORT g_uni_st[4];                                 /* DEV_INFO, BSS_INFO at bring-up; last join command   */
ULONG  g_uni_val[4];
UCHAR  g_uh_cid[8], g_uh_tag[8];                    /* the last 8 UNI commands: cid, first tlv tag,         */
USHORT g_uh_st[8];                                  /* McuSend status and firmware status                  */
ULONG  g_uh_val[8];
USHORT g_uh_n;

/* send a UNI command and wait; answer: le32 status at +40 (mt76_connac2_mcu_uni_event, after the 36-byte rxd).
 * Returns 0 = OK, else ST_NOTX / ST_NOEVT. A firmware error status is recorded (status text, UNIHIST=) but
 * not fatal: the stand-alone driver never checked it and its joins went through.                          */
static USHORT uni_slot(UCHAR cid, USHORT plen, USHORT slot)
{
   USHORT st, k = (USHORT)(g_uh_n & 7);
   UCHAR tag = (UCHAR)((cid == MCU_UNI_CMD_STA_REC_UPDATE) ? g_pl[8] : g_pl[4]);
   ULONG v = 0;

   g_kind = MK_UNI;
   st = mt_mcu(cid, plen, 1);
   if (st < ST_NOTX)
      v = (g_evtlen >= 44) ? evt32(40) : 0xFFFFFFFEUL;
   g_uni_st[slot] = st;
   g_uni_val[slot] = v;
   g_uh_cid[k] = cid;
   g_uh_tag[k] = tag;
   g_uh_st[k] = st;
   g_uh_val[k] = v;
   g_uh_n++;
   if (st >= ST_NOTX)
      return st;
   return 0;
}

static USHORT uni(UCHAR cid, USHORT plen)
{
   return uni_slot(cid, plen, 3);
}

/* ---- bring-up objects: DEV_INFO_UPDATE + BSS_INFO_UPDATE (basic, disconnected) --------------------------- */
int mt_dev_bss_init(void)
{
   USHORT st;

   pl_zero(16);
   pl16(6, 12);                                     /* DEV_INFO_ACTIVE tlv                                 */
   g_pl[8] = 1;
   fmemcpy((UCHAR FAR *)g_pl + 10, (UCHAR FAR *)g_hw_mac, 6);
   st = uni_slot(MCU_UNI_CMD_DEV_INFO_UPDATE, 16, 0);
   if (st == ST_NOTX)
      return -1;
   pl_zero(36);
   pl16(6, 32);                                     /* UNI_BSS_INFO_BASIC                                  */
   g_pl[8] = 1;                                     /* active                                              */
   pl32(12, 0x00010001UL);                          /* CONNECTION_INFRA_STA                                */
   g_pl[16] = 1;                                    /* disconnected                                        */
   st = uni_slot(MCU_UNI_CMD_BSS_INFO_UPDATE, 36, 1);
   /* like the stand-alone driver (whose scans worked): only a command the DMA did not take is fatal;
    * a missing answer or an error status is shown in the status text (DEVINFO= / BSSINFO=) */
   return st == ST_NOTX ? -1 : 0;
}

/* ---- receive ------------------------------------------------------------------------------------------------- */
static int same6(UCHAR FAR *a, UCHAR FAR *b)
{
   USHORT i;

   for (i = 0; i < 6; i++)
      if (a[i] != b[i])
         return 0;
   return 1;
}

void mt_rx_frame(UCHAR FAR *b, USHORT len)
{
   USHORT h = 24, v = 0, fl = 0, g3 = 0;
   UCHAR g = b[5], sec = (UCHAR)(b[6] & 0x1F), r0, r1;
   short rssi = -127;

   if (!g_hw_ready || len < 48)
      return;
   if (g & 0x40) h += 16;                           /* group 4                                             */
   if (g & 0x08) h += 16;                           /* group 1                                             */
   if (g & 0x10) h += 8;                            /* group 2                                             */
   if (g & 0x20) {                                  /* group 3: RXV, RCPI at +4                            */
      g3 = h;
      v = (USHORT)(h + 4);
      h += 8;
      if (g & 0x80) {                               /* group 5                                             */
         h += 24;
         v = h;
         h += 48;
      }
   }
   h = (USHORT)(h + 2 * (b[9] >> 6));               /* rxd2 HDR_OFFSET (alignment padding)                 */
   if (b[9] & 0x20)                                 /* header translated: not configured, not expected     */
      return;
   if (h + 24 > len)
      return;
   /* Beacons of our AP: is our AID set in the TIM (the AP holds unicast frames for us, it thinks we sleep)?
    * Then a null data frame with PM = 0 tells it that we are awake (at most every 200 ms). */
   if (b[h] == 0x80 && g_mnet && g_joined && g_jaid && len >= h + 36 && same6(b + h + 16, (UCHAR FAR *)g_mnet->bssid)) {
      USHORT q = (USHORT)(h + 36), aid = (USHORT)(g_jaid & 0x7FF), set = 0;

      g_tim_bcn++;
      while (q + 2 <= len) {
         USHORT el = b[q + 1];

         if (q + 2 + el > len)
            break;
         if (b[q] == 5 && el >= 4) {               /* TIM: dtim count, period, bitmap control, bitmap      */
            USHORT n1 = (USHORT)(b[q + 4] & 0xFE), k = (USHORT)(aid >> 3);

            g_tim_last = b[q + 4];
            if (k >= n1 && k <= n1 + el - 4 && (b[q + 5 + k - n1] & (1 << (aid & 7))))
               set = 1;
            break;
         }
         q = (USHORT)(q + 2 + el);
      }
      if (set) {
         g_tim_set++;
         if ((long)(dd_ms() - g_tim_t) >= 200L) {
            UCHAR nh[24];

            g_tim_t = dd_ms();
            fmemset((UCHAR FAR *)nh, 0, 24);
            nh[0] = 0x48;                          /* null data                                           */
            nh[1] = 0x01;                          /* To-DS, PM = 0                                       */
            fmemcpy((UCHAR FAR *)nh + 4, (UCHAR FAR *)g_mnet->bssid, 6);
            fmemcpy((UCHAR FAR *)nh + 10, (UCHAR FAR *)g_hw_mac, 6);
            fmemcpy((UCHAR FAR *)nh + 16, (UCHAR FAR *)g_mnet->bssid, 6);
            if (tx0((UCHAR FAR *)nh, 24, (UCHAR FAR *)0, 0, TXF_FIXED, AP_WCID) == 0)
               g_tim_null++;
         }
      }
   }
   if ((b[h] == 0xD0 || b[h] == 0xE0) && g_mnet && len >= h + 30 && same6(b + h + 10, (UCHAR FAR *)g_mnet->bssid)) {
      fmemcpy((UCHAR FAR *)g_act[g_act_n & 3], b + h + 24, 6);   /* category, action, ...              */
      g_act_n++;
   }
   /* receive security counters, data frames only: [0] unicast, [1] group-addressed */
   if ((b[h] & 0x0C) == 0x08) {
      UCHAR m = (UCHAR)(b[h + 4] & 1);

      if (g3 && g_mnet && same6(b + h + 10, (UCHAR FAR *)g_mnet->bssid)) {
         UCHAR md = (UCHAR)(b[g3 + 3] & 0x0F);        /* P-RXV0 TX_MODE, bits 27:24                          */

         g_rxm[m][md >= 8 ? 5 : (md > 4 ? 4 : md)]++;   /* ... VHT, HE                                   */
         if (!m) {                                  /* unicast: channel width and spatial streams          */
            ULONG v0 = get32(b + g3), now = dd_ms();
            UCHAR fm = (UCHAR)((v0 >> 12) & 7), rt = (UCHAR)(v0 & 0x7F);


            if ((long)(now - g_tp_t) >= 1000L) {    /* bytes per second, the best second                   */
               if (g_tp_cur > g_tp_max)
                  g_tp_max = g_tp_cur;
               g_tp_cur = 0;
               g_tp_t = now;
            }
            g_tp_cur += len;

            g_rxbw[fm > 3 ? 3 : fm]++;
            if (((md == 2 || md == 3) && rt >= 8) || (md >= 4 && ((v0 >> 7) & 7) >= 1))
               g_rx2ss++;
         }
      }

      if (m && same6(b + h + 16, (UCHAR FAR *)g_hw_mac))
         g_echo++;                                  /* our own broadcast, sent on by the AP: it took our frame */

      if (b[7] & 0x08)                 g_rxs[m][0]++;   /* FCS error                                           */
      else if (b[7] & 0x02)            g_rxs[m][1]++;   /* ICV error: decryption failed                        */
      else if (b[6] & 0x80 || b[7] & 0x01) g_rxs[m][2]++;   /* CM / CLM: no key for it                         */
      else if (sec)                    g_rxs[m][3]++;   /* decrypted                                           */
      else if (b[h + 1] & 0x40)        g_rxs[m][4]++;   /* protected, not decrypted, no error bit              */
      else                             g_rxs[m][5]++;   /* plain                                               */
      if (g_rxs_n < 4 && (b[7] & 0x0B || b[6] & 0x80 || (b[h + 1] & 0x40 && !sec))) {
         g_rxs_d1[g_rxs_n] = get32(b + 4);             /* rxd1 of the first bad ones: WLAN_IDX bits 9:0, ...  */
         g_rxs_fc[g_rxs_n] = b[h + 1];
         fmemcpy((UCHAR FAR *)g_rxs_a[g_rxs_n], b + h + 4, 18);   /* addr1, addr2, addr3                    */
         g_rxs_n++;
      }
   }
   if (b[7] & 0x0A)                                 /* rxd1 FCS error / ICV error                          */
      return;
   if (v) {
      r0 = b[v]; r1 = b[v + 1];
      rssi = (short)(((short)(r0 > r1 ? r0 : r1) - 220) / 2);
   }
   /* decrypted by the hardware: IV and MIC are stripped (mt7921_mac_fill_rx), so to the station this is a
    * plain frame. CM / CLM set = the key was missing: leave the protected bit, the station drops it. */
   if (sec && !(b[6] & 0x80) && !(b[7] & 0x01))
      b[h + 1] &= (UCHAR)~0x40;
   sta_rx_frame(b + h, (USHORT)(len - h), b[13], rssi, fl, 0UL);
}

/* PKT_TYPE_TXS: 8-dword records from dword 2; TXS0 bits 18:16 = ACK / RTS / queue timeout, TXS3 31:24 = PID */
void mt_txs(UCHAR FAR *b, USHORT len)
{
   USHORT p;

   for (p = 8; p + 32 <= len; p += 32) {
      UCHAR pid = b[p + 15], k = (UCHAR)(g_txs_n & 7);

      if (pid < 3 || pid >= 64)
         continue;
      g_txs_fc[k] = g_pidfc[pid];
      g_txs_err[k] = (UCHAR)(b[p + 2] & 0x07);
      g_txs_n++;
      g_txs_last = pid;
      if (pid == g_eapol_pid) {
         hw_note('S', (USHORT)g_txs_err[k]);      /* TX status of the EAPOL frame                         */
         g_eapol_pid = 0;
      }
      if ((g_pidfc[pid] & 0x0C) == 0x08) {
         ULONG w0 = get32(b + p);
         UCHAR md = (UCHAR)((w0 >> 6) & 0x0F), bw = (UCHAR)((w0 >> 29) & 7);

         g_txm[md >= 8 ? 5 : (md > 4 ? 4 : md)]++;                  /* MT_TXS0_TX_RATE mode: CCK OFDM HT-MF HT-GF VHT+   */
         g_txbw[bw > 3 ? 3 : bw]++;
         if (((w0 >> 10) & 7) >= 1)
            g_tx2ss++;
         if (g_txs_err[k]) g_txs_dbad++; else g_txs_dok++;
      } else {
         if (g_txs_err[k]) g_txs_mbad++; else g_txs_mok++;
      }
   }
}

void hw_note(UCHAR ev, USHORT val)
{
   USHORT k = (USHORT)(g_ev_n & 15);

   g_ev_c[k] = ev;
   g_ev_v[k] = val;
   g_ev_t[k] = dd_ms();
   g_ev_n++;
}

/* ---- transmit on ring 0 ---------------------------------------------------------------------------------------- */

static int tx0(UCHAR FAR *hdr, USHORT hlen, UCHAR FAR *body, USHORT blen, USHORT flags, UCHAR wcid)
{
   USHORT fl, next, slot, n = (USHORT)(hlen + blen);
   UCHAR FAR *b, FAR *d;
   UCHAR fc = hdr[0], ftype = (UCHAR)((fc >> 2) & 3), stype = (UCHAR)(fc >> 4), tid = 0;
   ULONG q, w;
   int fixed = (ftype != 2) || (flags & (HWTX_EAPOL | TXF_FIXED));

   if (!g_mt_on)                  { g_txe_state++; return -1; }
   if (n > TX_SLOT - 64 || hlen < 24) { g_txe_len++; return -1; }
   fl = rt_irq_save();
   if (rt_lock_acquire(&g_txlk, (USHORT)(rt_cpu_id() + 1))) {
      rt_irq_restore(fl);
      g_txe_lock++;
      return -2;
   }
   next = (USHORT)((g_rtx0.head + 1) % g_rtx0.n);
   if ((ULONG)next == mmio_rd(g_rtx0.regs + 0xC)) {   /* ring full                                        */
      g_tx_full++;
      rt_lock_release(&g_txlk);
      rt_irq_restore(fl);
      return -2;
   }
   slot = g_rtx0.head;
   b = DPTR(g_txslot[slot]);
   if (ftype == 2 && (fc & 0x80))
      tid = (UCHAR)(hdr[24] & 0x07);
   if (ftype != 2)        q = 0x10;                 /* ALTX0: management                                   */
   else if (flags & HWTX_EAPOL) q = 3;              /* AC_VO                                               */
   else                   q = 1;                    /* AC_BE                                               */

   fmemset(b, 0, 64);
   put32(b + 0, (ULONG)(n + 32) | (q << 25));       /* TX_BYTES, PKT_FMT CT (0), Q_IDX                     */
   put32(b + 4, 0x80020000UL | ((ULONG)(hlen >> 1) << 11) | ((ULONG)tid << 20) | wcid);
   w = ((ULONG)ftype << 4) | stype;                 /* frame type / sub type                               */
   if (fixed)
      w |= 0x80002000UL;                            /* FIX_RATE, HTC_VLD                                   */
   put32(b + 8, w);
   w = 15UL << 11;                                  /* REM_TX_COUNT 15                                     */
   if (!(g_txagg_on && fc == 0x88 && tid == 0))
      w |= 0x10000000UL;                            /* BA_DISABLE (no transmit block-ack session)          */
   if (flags & HWTX_PROTECT)
      w |= 0x00000002UL;                            /* PROTECT_FRAME: encrypt with the key in the WTBL     */
   put32(b + 12, w);
   if (fixed)                                       /* FIXED_BW, CCK 1M (2.4 GHz) / OFDM 6M (5 GHz)         */
      put32(b + 24, 0x00000004UL | ((g_jch > 14 ? 0x4BUL : 0x00UL) << 16));
   if (++g_pid >= 64)                               /* every frame: ask for a TX status report             */
      g_pid = 3;
   g_pidfc[g_pid] = fc;
   if (flags & HWTX_EAPOL)
      g_eapol_pid = g_pid;
   put32(b + 20, 0x00000400UL | g_pid);             /* dw5: TX_STATUS_HOST, PID                            */
   put32(b + 28, (24UL << 11) | ((ULONG)stype << 16) | ((ULONG)ftype << 20));
   put16(b + 32, (USHORT)(0x8000 | (slot + 1)));    /* hw TXP: msdu_id[0] = token                          */
   put32(b + 40, g_txslot[slot].phys + 64);         /* ptr[0].buf0                                         */
   put16(b + 44, (USHORT)(0x8000 | n));             /* len0 | LAST                                         */
   fmemcpy(b + 64, hdr, hlen);
   if (blen)
      fmemcpy(b + 64 + hlen, body, blen);
   if (fc == 0x88 && tid == 0) {                    /* QoS data TID 0: its own sequence numbers            */
      b[64 + 22] = (UCHAR)(g_qsn << 4);
      b[64 + 23] = (UCHAR)(g_qsn >> 4);
      g_qsn = (USHORT)((g_qsn + 1) & 0x0FFF);
   }

   d = DPTR(g_rtx0.desc) + slot * 16;
   put32(d + 0, g_txslot[slot].phys);
   put32(d + 8, 0);
   put32(d + 12, 0);
   put32(d + 4, ((ULONG)(64 | 0x4000)) << 16);      /* SD_LEN0 64, LAST_SEC0                               */
   g_rtx0.head = next;
   mmio_wr(g_rtx0.regs + 0x8, next);
   g_tx_frames++;
   rt_lock_release(&g_txlk);
   rt_irq_restore(fl);
   return 0;
}

int hw_mgmt_tx(UCHAR FAR *f, USHORT len)
{
   if (len < 24)
      return -1;
   return tx0(f, 24, f + 24, (USHORT)(len - 24), TXF_FIXED, AP_WCID);
}

/* A robust management frame (action, deauthentication) after the pairwise key, with PMF (802.11w): the
 * station has set the Protected bit; the MAC encrypts it with the WTBL key like a data frame. */
int hw_mgmt_tx_prot(UCHAR FAR *f, USHORT len)
{
   if (len < 24)
      return -1;
   return tx0(f, 24, f + 24, (USHORT)(len - 24), TXF_FIXED | HWTX_PROTECT, AP_WCID);
}

int hw_data_tx(UCHAR FAR *hdr, USHORT hlen, UCHAR FAR *body, USHORT blen, USHORT flags)
{
   return tx0(hdr, hlen, body, blen, flags, AP_WCID);
}

/* ---- scan (START_HW_SCAN, passive on DFS channels by the regulatory flags) ------------------------------------- */
int hw_scan(void)
{
   static UCHAR seq;
   USHORT st, i;

   if (!g_hw_ready)
      return -1;
   pl_zero(1186);
   seq = (UCHAR)((seq + 1) & 0x7F);
   if (!seq)
      seq = 1;
   g_pl[0] = seq;                                   /* seq_num, band 0                                     */
   g_pl[3] = 0x01;                                  /* wildcard SSID                                       */
   g_pl[6] = 0x20;                                  /* SCAN_FUNC_SPLIT_SCAN                                */
   g_pl[7] = 1;                                     /* version                                             */
   for (i = 0; i < 6; i++)
      g_pl[1110 + i] = 0xFF;                        /* bssid                                               */
   g_scan_done = 0;
   g_setq = MCU_Q_SET;
   st = mt_mcu(MCU_CE_CMD_START_HW_SCAN, 1186, 0);
   if (st >= ST_NOTX)
      return -4;
   if (hw_wait(&g_scan_done, 12000))
      return -5;
   return 0;
}

/* no 40/80 MHz yet: 20 MHz only */
/* Wider channels (Netherlands / CE, the channel list of SET_CHAN_DOMAIN): 40 MHz on 2.4 GHz 1..13 and on the 5 GHz
 * pairs 36..64, 100..140; 80 MHz on the 5 GHz blocks 36-48, 52-64, 100-112, 116-128. */
int hw_chan_ht40(UCHAR ch)
{
   return (ch >= 1 && ch <= 13) || (ch >= 36 && ch <= 64) || (ch >= 100 && ch <= 140);
}

int hw_chan_vht80(UCHAR ch)
{
   return (ch >= 36 && ch <= 64) || (ch >= 100 && ch <= 128);
}

/* the operating width for the firmware: 0 = 20, 1 = 40, 2 = 80 MHz; centre channel */
static UCHAR op_bw(void)  { return (UCHAR)(g_j80 ? 2 : (g_j40 ? 1 : 0)); }
static UCHAR op_centre(void)
{
   if (g_j80)
      return g_jcf0;
   if (g_j40)
      return (UCHAR)(g_jsco == 1 ? g_mnet->ch + 2 : g_mnet->ch - 2);
   return g_mnet->ch;
}

/* ---- join objects -------------------------------------------------------------------------------------------------- */
static UCHAR has_wmm(void) { return (UCHAR)(g_mnet && g_mnet->wmm); }

/* mt7921_mcu_sta_update for the AP: BASIC, PHY, RA, STATE, WTBL{GENERIC, RX, HDR_TRANS} */
static USHORT sta_rec(UCHAR state, USHORT aid)
{
   USHORT p, tlvs = 5, ht = (USHORT)(g_fwht && state && g_jht), cap = 0;
   USHORT vht = (USHORT)(ht && g_j80), he = (USHORT)(ht && g_jhe), wtlvs = 3, wlen = 52;
   UCHAR g5 = (UCHAR)(g_mnet->ch > 14);

   if (ht) {                                        /* mac80211's sta ht_cap: the AP's, limited to ours    */
      cap = (USHORT)((g_jhtcap & 0x000C) | (g_jhtcap & 0x0020));   /* SM power save, short GI 20       */
      if (g_j40)
         cap |= (USHORT)(g_jhtcap & 0x0042);        /* 40 MHz, short GI 40                                 */
      tlvs++;
      wtlvs++;
      wlen += 12;
   }
   if (vht) {
      tlvs++;
      wtlvs++;
      wlen += 8;
   }
   if (he)
      tlvs += 2;                                    /* STA_REC_HE + STA_REC_HE_V2                          */
   pl_zero(256);
   g_pl[1] = AP_WCID;                               /* sta_req_hdr: bss 0, wlan_idx_lo                     */
   g_pl[4] = 1;                                     /* is_tlv_append                                       */
   p = 8;                                           /* STA_REC_BASIC                                       */
   pl16(p, 0); pl16(p + 2, 20);
   pl32(p + 4, 0x00010002UL);                       /* CONNECTION_INFRA_AP                                 */
   g_pl[p + 8] = 2;                                 /* CONN_STATE_PORT_SECURE                              */
   g_pl[p + 9] = has_wmm();
   pl16(p + 10, state ? aid : 0);
   fmemcpy((UCHAR FAR *)g_pl + p + 12, (UCHAR FAR *)g_mnet->bssid, 6);
   pl16(p + 18, state ? 1 : 3);                     /* EXTRA_INFO_VER (| NEW)                              */
   p += 20;
   if (ht) {                                        /* STA_REC_HT                                          */
      pl16(p, 9); pl16(p + 2, 8);
      pl16(p + 4, cap);
      p += 8;
   }
   if (vht) {                                       /* STA_REC_VHT: cap, rx / tx MCS map (the AP's, our streams) */
      USHORT map = (USHORT)(g_jvrx[0] | (g_jvrx[1] << 8));

      map = (USHORT)(g_jnss >= 2 ? (map | 0xFFF0) : (map | 0xFFFC));
      pl16(p, 0x0A); pl16(p + 2, 16);
      pl32(p + 4, (g_jvsgi80 ? 0x00000020UL : 0) | ((ULONG)(g_jvexp & 7) << 23));
      pl16(p + 8, map);
      pl16(p + 10, map);
      p += 16;
   }
   if (he) {                                        /* STA_REC_HE (mt76_connac_mcu_sta_he_tlv), the AP's caps */
      USHORT map = (USHORT)(g_jhe_mcs[0] | (g_jhe_mcs[1] << 8));
      ULONG hc = 0;

      map = (USHORT)(g_jnss >= 2 ? (map | 0xFFF0) : (map | 0xFFFC));
      if (g_jhe_mac[0] & 0x01)
         hc |= 1UL << 0;                            /* STA_REC_HE_CAP_HTC                                  */
      if (g_jhe_mac[2] & 0x08)
         hc |= 1UL << 2;                            /* BSR                                                 */
      if (g_jhe_mac[3] & 0x02)
         hc |= 1UL << 3;                            /* OM control                                          */
      if (g_jhe_phy[1] & 0x20)
         hc |= 1UL << 6;                            /* STA_REC_HE_CAP_LDPC (bit 6, not 5 = dual band)      */
      if (g_jhe_phy[2] & 0x04)
         hc |= 1UL << 9;                            /* STBC TX <= 80 MHz                                   */
      if (g_jhe_phy[2] & 0x08)
         hc |= 1UL << 10;                           /* STBC RX <= 80 MHz                                   */
      if (g_jhe_phy[1] & 0x40)
         hc |= 1UL << 13;                           /* SU PPDU 1x LTF 0.8 us GI                            */
      if (g_jhe_phy[2] & 0x02)
         hc |= 1UL << 17;                           /* NDP 4x LTF 3.2 us GI                                */
      pl16(p, 0x0E); pl16(p + 2, 28);
      pl32(p + 4, hc);
      g_pl[p + 8] = (UCHAR)((g_jhe_mac[1] >> 2) & 3);    /* t_frame_dur                                    */
      g_pl[p + 9] = (UCHAR)((g_jhe_mac[3] >> 3) & 3);    /* max_ampdu_exp                                  */
      g_pl[p + 10] = (UCHAR)((g_jhe_phy[0] >> 1) & 0x7F);   /* bw_set                                      */
      g_pl[p + 11] = (UCHAR)((g_jhe_phy[1] >> 4) & 1);   /* device_class                                   */
      g_pl[p + 17] = (UCHAR)(g_jhe_phy[1] & 0x0F);  /* punc_pream_rx                                       */
      g_pl[p + 18] = 2;                             /* pkt_ext                                             */
      pl16(p + 20, map);                            /* max_nss_mcs[BW80]: the AP's rx map, our streams     */
      pl16(p + 22, 0xFFFF);
      pl16(p + 24, 0xFFFF);
      p += 28;                                      /* STA_REC_HE_V2 (mt76_connac_mcu_sta_he_tlv_v2): raw caps */
      pl16(p, 0x19); pl16(p + 2, 28);
      fmemcpy((UCHAR FAR *)g_pl + p + 4, (UCHAR FAR *)g_jhe_mac, 6);
      fmemcpy((UCHAR FAR *)g_pl + p + 10, (UCHAR FAR *)g_jhe_phy, 11);
      g_pl[p + 21] = 2;                             /* pkt_ext                                             */
      pl16(p + 22, map);
      pl16(p + 24, 0xFFFF);
      pl16(p + 26, 0xFFFF);
      p += 28;
   }
   pl16(p, 0x15); pl16(p + 2, 12);                  /* STA_REC_PHY                                         */
   pl16(p + 4, g5 ? 0x0015 : 0x000F);               /* basic rates                                         */
   g_pl[p + 6] = (UCHAR)((g5 ? 0x08 : 0x03) | (ht ? 0x10 : 0) | (vht ? 0x20 : 0) | (he ? 0x40 : 0));   /* OFDM / DSSS+ERP | HT | VHT */
   if (ht)
      g_pl[p + 7] = (UCHAR)(g_ampdu_par & 0x1F);    /* A-MPDU factor, density                              */
   p += 12;                                         /* STA_REC_RA: legacy rates, HT MCS                    */
   pl16(p, 1); pl16(p + 2, 16);
   pl16(p + 4, g5 ? 0x3FC0 : 0x3FCF);
   if (ht) {
      g_pl[p + 6] = g_jht_mcs[0];
      if (g_jnss >= 2)
         g_pl[p + 7] = g_jht_mcs[1];
   }
   p += 16;                                         /* STA_REC_STATE                                       */
   pl16(p, 7); pl16(p + 2, 12);
   g_pl[p + 8] = state;                             /* 0 NONE, 2 ASSOC                                     */
   if (vht)                                         /* vht_opmode: the AP's bandwidth and rx streams       */
      g_pl[p + 9] = (UCHAR)(op_bw() | ((g_jnss - 1) << 4));
   p += 12;                                         /* STA_REC_WTBL                                        */
   pl16(p, 13); pl16(p + 2, wlen);
   g_pl[p + 4] = AP_WCID;
   g_pl[p + 5] = 1;                                 /* WTBL_RESET_AND_SET                                  */
   pl16(p + 6, wtlvs);
   p += 12;                                         /* WTBL_GENERIC                                        */
   pl16(p, 0); pl16(p + 2, 20);
   fmemcpy((UCHAR FAR *)g_pl + p + 4, (UCHAR FAR *)g_mnet->bssid, 6);
   g_pl[p + 13] = has_wmm();
   pl16(p + 16, aid);                               /* partial_aid                                         */
   p += 20;                                         /* WTBL_RX                                             */
   pl16(p, 1); pl16(p + 2, 12);
   g_pl[p + 5] = 1; g_pl[p + 6] = 1; g_pl[p + 7] = 1;
   p += 12;                                         /* WTBL_HDR_TRANS: to_ds, no_rx_trans                  */
   pl16(p, 6); pl16(p + 2, 8);
   g_pl[p + 4] = 1;
   g_pl[p + 6] = 1;
   p += 8;
   if (ht) {                                        /* WTBL_HT: ht, ldpc, af, mm                           */
      pl16(p, 2); pl16(p + 2, 12);
      g_pl[p + 4] = 1;
      g_pl[p + 6] = (UCHAR)(g_ampdu_par & 3);
      g_pl[p + 7] = (UCHAR)((g_ampdu_par >> 2) & 7);
      p += 12;
   }
   if (vht) {                                       /* WTBL_VHT: ldpc, dyn_bw, vht, txop_ps                */
      pl16(p, 3); pl16(p + 2, 8);
      g_pl[p + 6] = 1;
      p += 8;
   }
   pl16(2, tlvs);                                   /* tlv_num                                             */
   return uni(MCU_UNI_CMD_STA_REC_UPDATE, p);
}

/* our own BSS entry (wcid 19, Linux sta = NULL): only WTBL{GENERIC peer = BSSID, muar 0xE; RX; HDR_TRANS} */
static USHORT vif_sta_rec(void)
{
   USHORT p = 8;

   pl_zero(60);
   g_pl[1] = OWN_WCID;
   pl16(2, 1);
   g_pl[4] = 1;
   g_pl[5] = 0x0E;                                  /* muar_idx                                            */
   pl16(p, 13); pl16(p + 2, 52);
   g_pl[p + 4] = OWN_WCID;
   g_pl[p + 5] = 1;
   pl16(p + 6, 3);
   p += 12;
   pl16(p, 0); pl16(p + 2, 20);
   fmemcpy((UCHAR FAR *)g_pl + p + 4, (UCHAR FAR *)g_mnet->bssid, 6);
   g_pl[p + 10] = 0x0E;
   p += 20;
   pl16(p, 1); pl16(p + 2, 12);
   g_pl[p + 5] = 1; g_pl[p + 6] = 1; g_pl[p + 7] = 1;
   p += 12;
   pl16(p, 6); pl16(p + 2, 8);
   g_pl[p + 4] = 1;
   g_pl[p + 6] = 1;
   return uni(MCU_UNI_CMD_STA_REC_UPDATE, 60);
}

/* BSS_INFO_UPDATE: basic (+QBSS), and when connected RLM (channel) */
/* mt76_connac_mcu_uni_add_bss with he_support: UNI_BSS_INFO_HE_BASIC (rts threshold, pe duration, our HE-MCS
 * map) and UNI_BSS_INFO_BSS_COLOR (the AP's colour from its HE operation element). */
static USHORT bss_he(void)
{
   UCHAR m = (UCHAR)((g_hw_nss >= 2 && g_maxnss >= 2) ? 0xFA : 0xFE);

   pl_zero(28);
   pl16(4, 5); pl16(6, 16);                         /* UNI_BSS_INFO_HE_BASIC                               */
   pl16(8, g_jherts ? g_jherts : 0x3FF);            /* he_rts_thres                                        */
   g_pl[10] = 0;                                    /* he_pe_duration                                      */
   g_pl[11] = 0;                                    /* su_disable                                          */
   g_pl[12] = m; g_pl[13] = 0xFF;                   /* max_nss_mcs[BW80]: MCS 0-11                         */
   g_pl[14] = 0xFF; g_pl[15] = 0xFF;                /* 160, 80+80: none                                    */
   g_pl[16] = 0xFF; g_pl[17] = 0xFF;
   pl16(20, 4); pl16(22, 8);                        /* UNI_BSS_INFO_BSS_COLOR                              */
   g_pl[24] = (UCHAR)((g_jhecolor & 0x80) ? 0 : 1); /* enable                                              */
   g_pl[25] = (UCHAR)(g_jhecolor & 0x3F);
   return uni(MCU_UNI_CMD_BSS_INFO_UPDATE, 28);
}

static USHORT bss_info(int connected)
{
   USHORT st;
   UCHAR g5 = (UCHAR)(g_mnet->ch > 14);

   pl_zero(44);
   pl16(6, 32);                                     /* UNI_BSS_INFO_BASIC                                  */
   g_pl[8] = 1;
   pl32(12, 0x00010001UL);                          /* CONNECTION_INFRA_STA                                */
   g_pl[16] = (UCHAR)(connected ? 0 : 1);
   if (connected)
      fmemcpy((UCHAR FAR *)g_pl + 18, (UCHAR FAR *)g_mnet->bssid, 6);
   pl16(24, OWN_WCID);                              /* bmc_tx_wlan_idx                                     */
   pl16(26, g_jbcn ? g_jbcn : 100);
   g_pl[28] = (UCHAR)(g_jdtim ? g_jdtim : 1);
   g_pl[29] = (UCHAR)(g5 ? 0x01 : 0x06);            /* phymode A / B|G                                     */
   pl16(30, OWN_WCID);                              /* sta_idx                                             */
   pl16(32, g5 ? 0x08 : 0x03);                      /* nonht_basic_phy                                     */
   if (g_fwht) {                                    /* as mt76_connac_mcu_uni_add_bss: | GN / AN; ERP / OFDM index */
      g_pl[29] = (UCHAR)(g5 ? (0x11 | (g_j80 ? 0x20 : 0)) : 0x0E);
      pl16(32, g5 ? 3 : 1);
      if (connected && g_jhe)
         g_pl[29] |= (UCHAR)(g5 ? 0x80 : 0x40);     /* PHY_MODE_AX_5G / AX_24G                             */
   }
   pl16(36, 15); pl16(38, 8);                       /* UNI_BSS_INFO_QBSS                                   */
   g_pl[40] = has_wmm();
   st = uni(MCU_UNI_CMD_BSS_INFO_UPDATE, 44);
   if (st || !connected)
      return st;
   pl_zero(24);                                     /* UNI_BSS_INFO_RLM                                    */
   pl16(4, 2); pl16(6, 20);
   g_pl[8] = g_mnet->ch;                            /* control channel                                     */
   g_pl[9] = op_centre();                           /* centre channel                                      */
   g_pl[11] = op_bw();                              /* CMD_CBW_20 / 40 / 80 MHZ                            */
   if (g_pl[8] < g_pl[9])
      g_pl[16] = 1;                                 /* sco: SCA                                            */
   else if (g_pl[8] > g_pl[9])
      g_pl[16] = 3;                                 /* SCB                                                 */
   if (g_j40)
      g_pl[15] = 4;                                 /* ht_op_info: 40 MHz allowed                          */
   g_pl[12] = 2;                                    /* tx streams                                          */
   g_pl[13] = 3;                                    /* rx chain mask                                       */
   g_pl[14] = 1;                                    /* short_st                                            */
   g_pl[17] = g5;                                   /* nl80211 band                                        */
   return uni(MCU_UNI_CMD_BSS_INFO_UPDATE, 24);
}

/* UNI ROC acquire (JOIN) / abort */
static USHORT roc(int acquire, UCHAR ch, USHORT ms)
{
   pl_zero(28);
   if (acquire) {
      pl16(4, 0); pl16(6, 24);                      /* UNI_ROC_ACQUIRE                                     */
      g_pl[9]  = g_roc_token;
      g_pl[10] = ch;
      g_pl[12] = (UCHAR)(ch > 14 ? 2 : 1);
      g_pl[14] = ch;
      g_pl[17] = ch;
      g_pl[19] = 0;                                 /* MT7921_ROC_REQ_JOIN                                 */
      pl32(20, ms);
      g_pl[24] = 0xFF;                              /* dbdc band: auto                                     */
      g_kind = MK_UNI;
      return mt_mcu(MCU_UNI_CMD_ROC, 28, 0);
   }
   pl16(4, 1); pl16(6, 12);                         /* UNI_ROC_ABORT                                       */
   g_pl[9]  = g_roc_token;
   g_pl[10] = 0xFF;
   g_kind = MK_UNI;
   return mt_mcu(MCU_UNI_CMD_ROC, 16, 0);
}

static void roc_release(void)
{
   if (g_roc_held) {
      roc(0, 0, 0);
      g_roc_held = 0;
   }
}

/* mt792x_mac_set_timeing: CCK/OFDM timeouts, SIFS and slot time */
static void set_timing(UCHAR ch, int short_slot)
{
   ULONG icr = 0x00000968UL;                        /* EIFS 360, RIFS 2                                    */

   icr |= (ch > 14) ? 0x00100000UL : 0x000A0000UL;                  /* SIFS 16 / 10                      */
   icr |= (ch > 14 || short_slot) ? 0x09000000UL : 0x14000000UL;    /* slot 9 / 20                       */
   mt_set(0x00020C80UL, 0x00000300UL);              /* ARB_SCR: TX/RX off                                  */
   mt_wr(0x00021090UL, 0x003000E7UL);               /* TMAC_CDTR                                           */
   mt_wr(0x00021094UL, 0x001C003CUL);               /* TMAC_ODTR                                           */
   mt_wr(0x000210A4UL, icr);                        /* TMAC_ICR0                                           */
   mt_clr(0x00020C80UL, 0x00000300UL);
}

/* mt7921_mcu_set_tx: EDCA of the four access categories (mac80211's WMM defaults for OFDM), CE SET_EDCA_PARMS.
 * Record order as Linux to_aci[] = { 1, 0, 2, 3 } for VO, VI, BE, BK: VI, VO, BE, BK.                       */
static void set_edca(void)
{
   static const USHORT par[4][4] = {        /* cw_min, cw_max, txop, aifs in record order                       */
      {  7,   15, 94, 2 },                  /* VI                                                               */
      {  3,    7, 47, 2 },                  /* VO                                                               */
      { 15, 1023,  0, 3 },                  /* BE                                                               */
      { 15, 1023,  0, 7 }                   /* BK                                                               */
   };
   USHORT i;

   pl_zero(44);
   for (i = 0; i < 4; i++) {
      pl16((USHORT)(i * 10 + 0), par[i][0]);
      pl16((USHORT)(i * 10 + 2), par[i][1]);
      pl16((USHORT)(i * 10 + 4), par[i][2]);
      pl16((USHORT)(i * 10 + 6), par[i][3]);
   }
   g_pl[40] = 0;                                    /* bss_idx                                             */
   g_pl[41] = has_wmm();                            /* qos                                                 */
   g_pl[42] = 0;                                    /* wmm_idx                                             */
   g_setq = MCU_Q_SET;
   (void)mt_mcu(MCU_CE_CMD_SET_EDCA_PARMS, 44, 0);
}

int hw_join_prepare(net_t *n)
{
   USHORT cap = get16((UCHAR FAR *)n->ie + 10);

   if (!g_hw_ready)
      return -1;
   roc_release();
   g_mnet = n;
   g_tim_bcn = g_tim_set = g_tim_null = g_echo = g_act_n = g_ev_n = 0;
   fmemset((UCHAR FAR *)g_rxm, 0, sizeof(g_rxm));
   fmemset((UCHAR FAR *)g_rxbw, 0, sizeof(g_rxbw));
   fmemset((UCHAR FAR *)g_txm, 0, sizeof(g_txm));
   fmemset((UCHAR FAR *)g_txbw, 0, sizeof(g_txbw));
   g_rx2ss = g_tx2ss = 0;
   g_tp_cur = g_tp_max = 0;
   set_timing(n->ch, (cap & 0x0400) != 0);
   if (sta_rec(0, 0)) {
      dd_err("MT7921: STA_REC (AP, NONE) failed", g_uni_val[3]);
      return -1;
   }
   g_roc_token++;
   g_roc_granted = 0;
   if (roc(1, n->ch, g_sae ? 9000 : 4000) >= ST_NOTX)   /* SAE: the supplicant's exchange comes first */
      return -1;
   g_roc_held = 1;
   if (hw_wait(&g_roc_granted, 1000)) {
      dd_err("MT7921: no ROC grant for channel", n->ch);
      roc_release();
      return -1;
   }
   return 0;
}

int hw_join_complete(void)
{
   if (!g_mnet)
      return -1;
   g_jnss = 1;                                      /* two streams if both sides can                       */
   if (g_hw_nss >= 2 && g_maxnss >= 2 && g_jht && g_jht_mcs[1])
      g_jnss = 2;
   if (g_j80 && ((g_jvrx[0] >> 2) & 3) == 3)
      g_jnss = 1;
   if (bss_info(1)) { dd_err("MT7921: BSS_INFO (connected) failed", g_uni_val[3]); return -1; }
   if (g_jhe && g_fwht)
      (void)bss_he();
   if (sta_rec(2, g_jaid)) { dd_err("MT7921: STA_REC (AP, ASSOC) failed", g_uni_val[3]); return -1; }
   if (vif_sta_rec()) { dd_err("MT7921: STA_REC (own BSS) failed", g_uni_val[3]); return -1; }
   /* mt7921_mcu_uni_bss_ps: power save off (device awake). Without it the firmware starts its own power
    * save after a few idle seconds: the AP then buffers our unicast frames, only broadcasts get through. */
   pl_zero(12);
   pl16(4, 21); pl16(6, 8);                         /* UNI_BSS_INFO_PS                                     */
   g_pl[8] = 0;                                     /* ps_state 0: awake                                   */
   (void)uni(MCU_UNI_CMD_BSS_INFO_UPDATE, 12);
   set_edca();
   if (!g_mnet->sec)
      roc_release();                                /* open network: no keys to wait for                   */
   return 0;
}

void hw_leave(void)
{
   g_txagg_on = 0;
   g_gtk_ok = 0;
   roc_release();
   if (g_mnet && g_hw_ready)
      bss_info(0);
   g_mnet = 0;
}

/* ---- keys: STA_REC_KEY_V2 (mt76_connac_mcu_sta_key_tlv), CCMP only ----------------------------------------------- */
static int key_cmd(UCHAR FAR *key, USHORT pairwise, UCHAR idx, int add)
{
   UCHAR wcid = (UCHAR)(pairwise ? AP_WCID : OWN_WCID);

   pl_zero(52);
   g_pl[1] = wcid;
   pl16(2, 1);
   g_pl[4] = 1;
   g_pl[5] = (UCHAR)(pairwise ? 0 : 0x0E);
   pl16(8, 0x11);                                   /* STA_REC_KEY_V2                                      */
   g_pl[12] = (UCHAR)(add ? 0 : 1);                 /* SET_KEY = 0, DISABLE_KEY = 1                        */
   if (add) {
      pl16(10, 44);
      g_pl[13] = 1;                                 /* n_cipher                                            */
      g_pl[16] = 5;                                 /* MCU_CIPHER_AES_CCMP                                 */
      g_pl[17] = 36;                                /* cipher_len                                          */
      g_pl[18] = idx;
      g_pl[19] = 16;
      fmemcpy((UCHAR FAR *)g_pl + 20, key, 16);
      return uni(MCU_UNI_CMD_STA_REC_UPDATE, 52) ? -1 : 0;
   }
   pl16(10, 8);
   return uni(MCU_UNI_CMD_STA_REC_UPDATE, 16) ? -1 : 0;
}


/* PMF: the IGTK (BIP-CMAC-128) for our BSS entry, sent with the group key as two ciphers in one STA_REC_KEY_V2
 * (mt76_connac_mcu_sta_key_tlv with the BIP key, as Sigurd Fastenrath's MT7922 driver does it). */
int hw_igtk_set(UCHAR FAR *igtk, UCHAR idx)
{
   if (!g_hw_ready || !g_gtk_ok)
      return -1;
   pl_zero(88);
   g_pl[1] = OWN_WCID;
   pl16(2, 1);
   g_pl[4] = 1;
   g_pl[5] = 0x0E;
   pl16(8, 0x11); pl16(10, 80);                     /* STA_REC_KEY_V2, two sec_key entries                 */
   g_pl[12] = 0;                                    /* SET_KEY                                             */
   g_pl[13] = 2;                                    /* n_cipher                                            */
   g_pl[16] = 5;                                    /* entry 1: the group key, CCMP                        */
   g_pl[17] = 36;
   g_pl[18] = g_gtk_idx;
   g_pl[19] = 16;
   fmemcpy((UCHAR FAR *)g_pl + 20, (UCHAR FAR *)g_gtk, 16);
   g_pl[52] = 10;                                   /* entry 2: MCU_CIPHER_BIP_CMAC_128                    */
   g_pl[53] = 36;
   g_pl[54] = idx;
   g_pl[55] = 16;
   fmemcpy((UCHAR FAR *)g_pl + 56, igtk, 16);
   hw_note('I', idx);
   return uni(MCU_UNI_CMD_STA_REC_UPDATE, 88) ? -1 : 0;
}

int hw_key_set(UCHAR FAR *key, USHORT klen, USHORT pairwise, UCHAR idx)
{
   int rc;

   if (klen != 16 || !g_hw_ready)
      return -1;
   if (pairwise) {                                  /* the last EAPOL frame (4-way message 4) must be on air */
      ULONG t0 = dd_ms();                           /* before the key is in the WTBL                       */

      while (g_txs_last != g_pid && (long)(dd_ms() - t0) < 300L) {
         hw_service();
         dd_msleep(2);
      }
      g_key_wait = (USHORT)(dd_ms() - t0);
   }
   hw_note((UCHAR)(pairwise ? 'K' : 'G'), idx);
   if (!pairwise) {
      fmemcpy((UCHAR FAR *)g_gtk, key, 16);
      g_gtk_idx = idx;
      g_gtk_ok = 1;
   }
   rc = key_cmd(key, pairwise, idx, 1);
   if (pairwise)
      roc_release();                                /* Linux keeps the JOIN ROC until the port is open     */
   return rc;
}

int hw_key_clear(USHORT pairwise, UCHAR idx)
{
   if (!g_hw_ready)
      return -1;
   return key_cmd((UCHAR FAR *)0, pairwise, idx, 0);
}

/* ---- aggregation: not yet (the station refuses ADDBA when hw_ba_start fails) --------------------------------------- */
/* Receive block-ack sessions (mt7921_mcu_uni_rx_ba -> mt76_connac_mcu_sta_ba, recipient): first a STA_REC_UPDATE
 * with WTBL{WTBL_BA}, then one with STA_REC_BA. The station's ADDBA handler runs on the receive path, so the
 * commands are queued and sent from the service routine (mt_ba_flush) on their own buffer, without waiting.
 * The frames are put back in order by the station (wlan/sta.c ba_input), as mt76 does in software. */
#define BAQ_N 8
static struct { UCHAR tid, en, step, type; USHORT ssn, win; } g_baq[BAQ_N];   /* type 2 recipient, 1 originator */
static USHORT g_baq_h, g_baq_t;
static UCHAR  g_bapl[64];
USHORT g_ba_cmds, g_ba_busy, g_ba_lost;

static int ba_queue(UCHAR tid, UCHAR en, USHORT ssn, USHORT win, UCHAR type)
{
   USHORT fl = rt_irq_save(), n = (USHORT)((g_baq_h + 1) % BAQ_N);
   int rc = -1;

   if (n != g_baq_t) {
      g_baq[g_baq_h].tid = tid;
      g_baq[g_baq_h].en = en;
      g_baq[g_baq_h].step = 0;
      g_baq[g_baq_h].type = type;
      g_baq[g_baq_h].ssn = ssn;
      g_baq[g_baq_h].win = win;
      g_baq_h = n;
      rc = 0;
   } else
      g_ba_lost++;
   rt_irq_restore(fl);
   return rc;
}

void mt_ba_flush(void)
{
   while (g_baq_t != g_baq_h) {
      USHORT k = g_baq_t, len;
      UCHAR tid = g_baq[k].tid, en = g_baq[k].en, ty = g_baq[k].type;

      if (!g_hw_ready || !g_mnet) {                 /* left the AP meanwhile: nothing to set up            */
         g_baq_t = (USHORT)((g_baq_t + 1) % BAQ_N);
         continue;
      }
      fmemset((UCHAR FAR *)g_bapl, 0, sizeof(g_bapl));
      g_bapl[1] = AP_WCID;                          /* sta_req_hdr: bss 0, wlan_idx_lo, 1 tlv, append      */
      g_bapl[2] = 1;
      g_bapl[4] = 1;
      if (g_baq[k].step == 0) {                     /* STA_REC_WTBL { wtbl_req_hdr WTBL_SET, WTBL_BA }     */
         put16((UCHAR FAR *)g_bapl + 8, 13);
         put16((UCHAR FAR *)g_bapl + 10, 40);
         g_bapl[12] = AP_WCID;
         g_bapl[13] = 2;                            /* WTBL_SET                                            */
         g_bapl[14] = 1;
         put16((UCHAR FAR *)g_bapl + 20, 8);        /* WTBL_BA, 28 bytes                                   */
         put16((UCHAR FAR *)g_bapl + 22, 28);
         g_bapl[24] = tid;
         g_bapl[25] = ty;                           /* MT_BA_TYPE_ORIGINATOR 1 / RECIPIENT 2               */
         put16((UCHAR FAR *)g_bapl + 32, en ? g_baq[k].win : 0);    /* ba_winsize                          */
         if (ty == 1) {                             /* originator: sn, ba_en                               */
            put16((UCHAR FAR *)g_bapl + 28, en ? g_baq[k].ssn : 0);
            g_bapl[30] = en;
         } else {
            fmemcpy((UCHAR FAR *)g_bapl + 34, (UCHAR FAR *)g_mnet->bssid, 6);   /* peer_addr              */
            g_bapl[40] = tid;                       /* rst_ba_tid                                          */
            g_bapl[41] = 0;                         /* RST_BA_MAC_TID_MATCH                                */
            g_bapl[42] = 1;                         /* rst_ba_sb                                           */
         }
         len = 48;
      } else {                                      /* STA_REC_BA                                          */
         put16((UCHAR FAR *)g_bapl + 8, 6);
         put16((UCHAR FAR *)g_bapl + 10, 12);
         g_bapl[12] = tid;
         g_bapl[13] = ty;                           /* originator / recipient                              */
         g_bapl[14] = 0;                            /* no A-MSDU                                           */
         g_bapl[15] = (UCHAR)(en ? (1 << tid) : 0);
         put16((UCHAR FAR *)g_bapl + 16, g_baq[k].ssn);
         put16((UCHAR FAR *)g_bapl + 18, en ? g_baq[k].win : 0);
         len = 20;
      }
      if (mt_mcu_async_uni(MCU_UNI_CMD_STA_REC_UPDATE, (UCHAR FAR *)g_bapl, len)) {
         g_ba_busy++;                               /* the command ring is in use: next service run        */
         return;
      }
      g_ba_cmds++;
      if (g_baq[k].step == 0)
         g_baq[k].step = 1;
      else
         g_baq_t = (USHORT)((g_baq_t + 1) % BAQ_N);
   }
}

int hw_ba_start(UCHAR tid, USHORT ssn, USHORT win)
{
   if (!g_hw_ready || !g_mnet || !g_rxba)
      return -1;
   return ba_queue(tid, 1, ssn, win, 2);
}

int hw_ba_stop(UCHAR tid)
{
   if (!g_hw_ready || !g_mnet)
      return 0;
   (void)ba_queue(tid, 0, 0, 0, 2);
   return 0;
}
/* Transmit aggregation, TID 0 (mt7921_mcu_uni_tx_ba -> mt76_connac_mcu_sta_ba, originator). Our QoS data frames
 * of TID 0 carry their own sequence numbers (g_qsn, set in tx0), so the starting sequence number of the ADDBA
 * request is known; once the AP accepts, the firmware gets WTBL_BA + STA_REC_BA and tx0 stops setting BA_DISABLE
 * for those frames: the hardware then builds the A-MPDUs. 'echo txba 0|1'. */

int hw_txagg_ok(void)
{
   return (g_txba && g_hw_ready && g_mnet && g_fwht && g_jht) ? 1 : 0;
}

USHORT hw_qos_sn(void)
{
   return g_qsn;
}

void hw_txagg_offer(UCHAR tid, USHORT win)
{
   if (!hw_txagg_ok() || tid)
      return;
   if (!win || win > 64)
      win = 64;
   if (!ba_queue(0, 1, g_qsn, win, 1)) {
      g_txagg_on = 1;
      g_txagg_n++;
   }
}

void hw_txagg_stop(UCHAR tid)
{
   if (tid || !g_txagg_on)
      return;
   g_txagg_on = 0;
   if (g_hw_ready && g_mnet)
      (void)ba_queue(0, 0, 0, 0, 1);
}
