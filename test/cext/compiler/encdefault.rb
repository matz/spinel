require_relative "encdefault"
def check_defaults
  values = DefaultEncodings.values
  p values[0] == Encoding.default_external
  p values[1] == Encoding.default_internal
  p values[2] == Encoding.default_external
  p values[3] == Encoding.default_internal
  p values[4] == Encoding.find("filesystem")
  p values[5] == Encoding.find("locale")
end

check_defaults
Encoding.default_external = Encoding::BINARY
Encoding.default_internal = Encoding::UTF_8
check_defaults
Encoding.default_external = Encoding::UTF_8
Encoding.default_internal = nil
check_defaults
