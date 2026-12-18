# spinel: int64
# RSA#n, e, d, p, q, dmp1, dmq1 and iqmp are BN values; a public key answers nil for the private ones.
require "openssl"

PEM = <<~PEM
-----BEGIN RSA PRIVATE KEY-----
MIICWwIBAAKBgQDvlOtChP7PfUFgesHAfviwZUAU2uapaYki6TjPBAwhN/vVz29G
i9EKknA7/QdzDBGfrQjSAcVZOYHMdoV0QQsutuWsQtYBGm5tbhF4642UPP6JjMsr
MNPD7dEnLQvmhIIdKlNcLZWw+L0/ya2Kbx+tDac7O7IOqBOWW67lScj+BQIDAQAB
AoGAbS02vDxxBcq1hSrLqlXyLCgnuJk8bc07Ah63lZbplCW37Go38jT60M+Et8GJ
qILCcTpf/5tw/ET5glwsWprdZc2aChmvH77DSyNAceT9MP+6sTSwGW99n3KZyhaP
lt7rhNn5r8/KKP9hn08gbL9KIncf+SJo+3dK4ftbI8sv5c0CQQD4BlW1DDyYONVL
+yKFYDi4YsmOvWuFpG8RptgVXvj+j4JYhAVmW5zaHSBaHExMo9mXY6e8o13p0uRX
cb4mojCzAkEA90kVbUgUXZBqGx0BU+sUYWOawueppHSX0DJlGiWgCZMU1iAjvKzS
7yhTEQnktNma0z1b+zqhjSiN9gjAZEICZwJASnisd2YrM5GtCdloLiAMJ+ERoBhk
FoafCu/L5e7UWKsCek15yZgsaplgQ25HwqNYDErR7KQo6LJ3+YGflL4SXQJAVA1f
XxnU8kiYCEc/oEqTTtcQT5d2rhODVp0KiGypjReVSYL7IrKLsAbA1VXLiz07xvlg
PnCbYOOb/TjUTD+zmQJAW8GqTQcT1H3pvMxque6WRTQyuzNjLDqPT7JDQ6mh7YpC
IZ7dfuUAxZtkK2tka2Niz/mtyCywPU3buLNOi6Fvzg==
-----END RSA PRIVATE KEY-----
PEM

rsa = OpenSSL::PKey::RSA.new(PEM)
puts rsa.n.class
puts rsa.n.num_bits
puts rsa.e.to_s
puts rsa.p * rsa.q == rsa.n
puts rsa.d % (rsa.p - 1) == rsa.dmp1
puts rsa.d % (rsa.q - 1) == rsa.dmq1
puts rsa.q.mod_inverse(rsa.p) == rsa.iqmp
lambda_n = ((rsa.p - 1) * (rsa.q - 1) / (rsa.p - 1).gcd(rsa.q - 1))[0]
puts (rsa.e * rsa.d % lambda_n).to_i
puts (rsa.p * rsa.q).num_bits
puts rsa.p.odd?
puts rsa.d.negative?

pub = rsa.public_key
puts pub.n == rsa.n
puts pub.e == rsa.e
p pub.d, pub.p, pub.q, pub.dmp1, pub.dmq1, pub.iqmp
