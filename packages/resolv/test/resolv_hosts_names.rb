require "resolv"
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_hosts_names_#{$$}")
File.write(path, <<~HOSTS)
  192.0.2.1 first alias # comment
  192.0.2.2 first
  192.0.2.1 second alias
  ::1 local
HOSTS
begin
  hosts = Resolv::Hosts.new(path)
  p hosts.getname("192.0.2.1")
  names = hosts.getnames("192.0.2.1")
  p names
  names.clear
  p hosts.each_name("192.0.2.1") { |name| puts name }
  p hosts.getnames("::1"), hosts.getaddresses("first")
  p hosts.getnames("192.0.2.3")
  p hosts.each_name("192.0.2.3") { |name| puts name }
  begin
    hosts.getname("192.0.2.3")
  rescue Resolv::ResolvError => e
    puts e.message.sub(path, "hosts")
  end
ensure
  File.delete(path)
end
