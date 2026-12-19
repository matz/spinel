# spinel: int64
# RbConfig::SIZEOF and RbConfig::LIMITS (rbconfig/sizeof), compared through
# what they mean rather than one machine's numbers: each is the target C
# compiler's value.
require "rbconfig"
require "rbconfig/sizeof"

p RbConfig::SIZEOF.all? { |k, v| k.is_a?(String) && v.is_a?(Integer) }
p RbConfig::SIZEOF["void*"] == RbConfig::SIZEOF["intptr_t"]
p RbConfig::SIZEOF.values_at("int8_t", "int16_t", "int32_t", "int64_t", "float", "double")
p RbConfig::SIZEOF["short"] <= RbConfig::SIZEOF["int"] && RbConfig::SIZEOF["int"] <= RbConfig::SIZEOF["long"]

p RbConfig::LIMITS.all? { |k, v| k.is_a?(String) && v.is_a?(Numeric) }
p RbConfig::LIMITS.values_at("SHRT_MIN", "SHRT_MAX", "USHRT_MAX", "INT8_MIN", "UINT8_MAX", "INT32_MIN", "UINT32_MAX")
p RbConfig::LIMITS.values_at("INT64_MIN", "INT64_MAX", "UINT64_MAX")
bits = 8 * RbConfig::SIZEOF["void*"]
p RbConfig::LIMITS["FIXNUM_MAX"] == 2**(bits - 2) - 1, RbConfig::LIMITS["FIXNUM_MIN"] == -2**(bits - 2)
p RbConfig::LIMITS["INTPTR_MAX"] == RbConfig::LIMITS["FIXNUM_MAX"] * 2 + 1
p RbConfig::LIMITS.values_at("DBL_MANT_DIG", "DBL_MAX", "DBL_EPSILON", "FLT_MAX")
p RbConfig::LIMITS["UINT64_MAX"].class, RbConfig::LIMITS["DBL_MIN"].class

# the CONFIG keys beside them
p RbConfig::CONFIG.values_at("MAJOR", "MINOR", "TEENY") == RUBY_VERSION.split(".")
p RbConfig::CONFIG["PATCHLEVEL"] == RUBY_PATCHLEVEL.to_s
p RbConfig::CONFIG.values_at("UNICODE_VERSION", "UNICODE_EMOJI_VERSION")
p RbConfig::TOPDIR.nil? || RbConfig::TOPDIR == RbConfig::CONFIG["prefix"]
