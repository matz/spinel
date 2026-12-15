# Etc.uname, Etc.sysconf and Etc.confstr read the system's configuration:
# uname a Hash of five Strings, sysconf an Integer (or nil for no limit)
# for an SC_ constant, confstr a String for a CS_ one, and an unknown
# variable raises Errno::EINVAL, as CRuby does. sysconfdir and systmpdir
# are Strings.
require "etc"

u = Etc.uname
p u.keys
p u.values.all? { |v| v.is_a?(String) }
p u[:sysname] == `uname -s`.chomp

p Etc.sysconf(Etc::SC_PAGESIZE) > 0
p Etc.sysconf(Etc::SC_CLK_TCK) > 0
p Etc.sysconf(Etc::SC_OPEN_MAX) > 0
p Etc.sysconf(Etc::SC_NPROCESSORS_ONLN) >= 1
v = Etc.sysconf(Etc::SC_CHILD_MAX)
p v.nil? || v.is_a?(Integer)
begin
  Etc.sysconf(-1)
rescue Errno::EINVAL => e
  p e.class
end

p Etc.confstr(Etc::CS_PATH).split(":").include?("/usr/bin")
begin
  Etc.confstr(-1)
rescue Errno::EINVAL => e
  p e.class
end

p Etc::PC_NAME_MAX.is_a?(Integer)
p Etc.sysconfdir.is_a?(String)
p Etc.systmpdir.is_a?(String) && File.directory?(Etc.systmpdir)
