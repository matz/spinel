# Spinel bundled `rbconfig/sizeof` -- a carried-C spin package (Path B).
#
# CRuby's RbConfig::SIZEOF (the size in bytes of each C type, by its C
# spelling) and RbConfig::LIMITS (the C integer and floating-point limits),
# both generated when Ruby is built. Here they are the C compiler's values
# for the target the program is compiled for (sp_rbconfig.c), read once as
# the package loads. A type or limit the platform lacks is left out, as
# CRuby leaves it out.
module RbConfig
  module SizeofNative
    native_lib "rbconfig"
    native_obj "packages/rbconfig/sp_rbconfig.o"
    native_func :sizeof_entry, [:int], :cstring, "sp_rbconfig_sizeof_entry"
    native_func :limits_entry, [:int], :cstring, "sp_rbconfig_limits_entry"
  end

  SIZEOF = {}
  i = 0
  while (e = SizeofNative.sizeof_entry(i)) != ""
    name, size = e.split("\t")
    SIZEOF[name] = size.to_i
    i += 1
  end

  # an unsigned max past the Integer's word (2**64 - 1 here, 2**32 - 1 on a
  # 32-bit target): String#to_i would overflow, a literal is the Bignum
  __wide = { "4294967295" => 4294967295, "18446744073709551615" => 18446744073709551615 }
  LIMITS = {}
  i = 0
  while (e = SizeofNative.limits_entry(i)) != ""
    name, v = e.split("\t")
    LIMITS[name] = if v.include?(".") || v.include?("e") then v.to_f
                   else __wide[v] || v.to_i
                   end
    i += 1
  end
end
