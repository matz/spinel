# A program with an RbConfig of its own: its CONFIG is what it says, not the
# build configuration's, so a `case` on its host OS is decided when it runs.
module RbConfig
  CONFIG = { "host_os" => "mingw32" }
end

case RbConfig::CONFIG["host_os"]
when /mswin|mingw/ then p :windows
else p :unix
end
p(RbConfig::CONFIG["host_os"] =~ /mingw/)
