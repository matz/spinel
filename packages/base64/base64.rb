# Spinel bundled `base64` -- a carried-C spin package (Path B).
#
# The codecs live in this package's C (sp_base64.c, linked only when
# `require "base64"` appears), which Native binds. Binary-safe: lengths ride
# the string header on both sides. The module functions are defs over them, so
# that each has a Method object (`map(&Base64.method(:encode64))`) and a
# program that includes Base64 calls them bare, as with CRuby's.
module Base64
  VERSION = "0.3.0"

  module Native
    native_lib "base64"
    native_obj "packages/base64/sp_base64.o"
    native_func :encode64,         [:string], :string, "sp_base64_encode64"
    native_func :decode64,         [:string], :string, "sp_base64_decode64"
    native_func :strict_encode64,  [:string], :string, "sp_base64_strict_encode64"
    native_func :strict_decode64,  [:string], :string, "sp_base64_strict_decode64"
    native_func :urlsafe_encode64, [:string], :string, "sp_base64_urlsafe_encode64"
    native_func :urlsafe_decode64, [:string], :string, "sp_base64_urlsafe_decode64"
  end

  module_function

  def encode64(bin)
    Native.encode64(bin)
  end

  # CRuby's decoders send the argument #unpack1 (#end_with? for the urlsafe
  # one), so anything but a String answers for itself there.
  def decode64(str)
    return Native.decode64(str) if str.is_a?(String)
    "#{str.unpack1("m")}"
  end

  def strict_encode64(bin)
    Native.strict_encode64(bin)
  end

  def strict_decode64(str)
    return Native.strict_decode64(str) if str.is_a?(String)
    "#{str.unpack1("m0")}"
  end

  # padding: false strips the trailing '=' fill (the only place '=' occurs in
  # base64 output).
  def urlsafe_encode64(bin, padding: true)
    s = Native.urlsafe_encode64(bin)
    padding ? s : s.delete("=")
  end

  def urlsafe_decode64(str)
    return Native.urlsafe_decode64(str) if str.is_a?(String)
    str = str.ljust((str.length + 3) & ~3, "=") if !str.end_with?("=") && str.length % 4 != 0
    "#{str.tr("-_", "+/").unpack1("m0")}"
  end
end
