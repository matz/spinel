require "resolv"
require "tmpdir"

path = File.join(Dir.tmpdir, "spinel_resolv_conf_#{$$}")
begin
  sample = <<~CONF
    # comment
    nameserver 192.0.2.1
      nameserver 192.0.2.4
    nameserver 2001:db8::1 ; comment
    nameserver 192.0.2.2 192.0.2.3
    domain old.test
    search a.test b.test # ignored
    options timeout:1 ndots:2
    options ndots:3 attempts:2
    unknown value
  CONF
  ["", sample, "search a.test b.test\ndomain c.test\n", "options ndots:4 ndots:bad ndots:3x\n"].each do |text|
    File.write(path, text)
    config = Resolv::DNS::Config.parse_resolv_conf(path)
    p config[:nameserver], config[:search], config[:ndots]
  end
ensure
  File.delete(path)
end
