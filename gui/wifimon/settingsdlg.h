// settingsdlg.h - settings dialog. Part of the mt7921-os2 WiFi GUI. GPL-2.0.
#pragma once
#include <QDialog>
#include "settings.h"

class QCheckBox;
class QLineEdit;
class QComboBox;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(const AppSettings &s, QWidget *parent = nullptr);
    AppSettings result() const;

private:
    QCheckBox *m_manage, *m_auto, *m_dhcp;
    QComboBox *m_window;
    QLineEdit *m_supp, *m_conf, *m_iface, *m_dhcpCmd, *m_extra;
};
