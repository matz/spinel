# lib/win32/overlay: what a native Windows build answers differently, read
# after packages/openssl/openssl.rb. A program links statically there, and
# libcrypto.a calls into winsock, CNG, GDI and the certificate store. The
# driver's -lws2_32 -lbcrypt (SPINEL_PLATFORM_LIBS) come ahead of the
# package's -lssl -lcrypto, where ld has nothing to take from them yet;
# these follow -lcrypto, as libcrypto.pc's Libs.private lists them.
module OpenSSL
  module Native
    ffi_lib "ws2_32"
    ffi_lib "gdi32"
    ffi_lib "crypt32"
    ffi_lib "bcrypt"
  end
end
