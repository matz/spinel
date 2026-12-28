# only an IP address family's protocol goes by a name in the dump
require "socket"
base = Addrinfo.tcp("127.0.0.1", 80)
[["AF_UNSPEC", ["127.0.0.1", "80"], "PF_INET"], ["AF_UNIX", "/x", "PF_UNIX"], ["AF_INET", ["127.0.0.1", "80"], "PF_INET"]].each do |af, ad, pf|
  ["IPPROTO_TCP", "IPPROTO_NOPE", 0, nil].each do |pr|
    begin
      b = Marshal.load(Marshal.dump(base), proc { |x| x.is_a?(Array) && x.size == 7 ? [af, ad, pf, "SOCK_STREAM", pr, nil, nil] : x })
      p [af, pr, b.protocol]
    rescue TypeError => e
      p [af, pr, e.message]
    end
  end
end
