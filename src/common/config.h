#pragma once
#include <string>

namespace Config {
    std::wstring GetApiHost();
    int GetApiPort();
    bool SetApiConfig(const std::wstring& host, int port);

    // 2.7 Публичный сертификат для проверки ЭЦП антивирусных баз
    const std::string AV_PUB_CERT_PEM =
        "-----BEGIN CERTIFICATE-----\n"
        "MIIDfDCCAmSgAwIBAgIJAPN2H6ilUbM+MA0GCSqGSIb3DQEBDAUAMGwxEDAOBgNV\n"
        "BAYTB1Vua25vd24xEDAOBgNVBAgTB1Vua25vd24xEDAOBgNVBAcTB1Vua25vd24x\n"
        "EDAOBgNVBAoTB1Vua25vd24xEDAOBgNVBAsTB1Vua25vd24xEDAOBgNVBAMTB1Vu\n"
        "a25vd24wHhcNMjYwMzI5MTAzMzI2WhcNMzYwMzI2MTAzMzI2WjBsMRAwDgYDVQQG\n"
        "EwdVbmtub3duMRAwDgYDVQQIEwdVbmtub3duMRAwDgYDVQQHEwdVbmtub3duMRAw\n"
        "DgYDVQQKEwdVbmtub3duMRAwDgYDVQQLEwdVbmtub3duMRAwDgYDVQQDEwdVbmtu\n"
        "b3duMIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAneP8qEBfvCQkalur\n"
        "eVFMCofDcHcRRXQJ5jSPX3h5kExMcdbhP7sBec8jsLwgdvf/e/MPkSQzhWNOP3+B\n"
        "YySZKjkWYBTMOhu5zTR2C6R8sWMC5gy8RC6G44PYvD/Vfm33wNYtwH0jOitiJUJk\n"
        "WkkolrLmJ+xVm9Fhx65CUDnvWH/W4Z+4bmEMwYEPm1A0jA01wLCBKeiM61WbRy0F\n"
        "mUGaNKkzglLhge3SyrrTlzJDeJ5pK6YBzzJNbqVe/TRpOkI/vRZ5rb2OTSGYH9Cf\n"
        "fFDqqLaSdytJYIRloUsdzxwbePUOFAhDcJxy/LGed3c7dvjcJR6yGA1UukY3k5H+\n"
        "zXA2twIDAQABoyEwHzAdBgNVHQ4EFgQUHs8VSZsR0xRkbuEw7fZQ+895aegwDQYJ\n"
        "KoZIhvcNAQEMBQADggEBAEZ7Q/Cl4/BVUIBzA/P4JzPCVYe4bRx5I9kli0bf4V6h\n"
        "GJa2cEV7mK/+mMwuZdSZXqydPddUOyoVCTRsGm3/5jhdumHjtqK6OWoEkku3gr0y\n"
        "lP4zpbme8V2Kp+muhJ/lhV+cAdvK50ky1cY5FbabRCxslyvjK/ZgIqRtDx+Khyio\n"
        "27GC7AuHaM0AWQJdTeUDqkGEhcy6Z9afGnjmENZbC46Tt+a2pVLUqNWr5g4V6jc5\n"
        "QuDpXB4/Qq3Ne7mIQg/sl8DAk2TdzDqdW4d4YRA68oPx36vZtmvGIMT8hYjgBM44\n"
        "QNa5hLKmbEKc4V+34k5KSCQFVcIhvrtj9fHr1x8UzjE=\n"
        "-----END CERTIFICATE-----\n";
}