# Net::SMTP over TLS against a server in this same program, with the test CA
# (net_https_read_deadlines' certificate for turn.jayang-dong.example):
# STARTTLS (EHLO again over TLS, AUTH PLAIN offered only there), implicit
# TLS (SMTPS), and the failures: a certificate the store does not trust, a
# host name the certificate does not name, a server without STARTTLS under
# starttls: :always (and the plain delivery :auto falls back to).
require "openssl"
require "net/smtp"

LEAF_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBdDCCARmgAwIBAgICFOUwCgYIKoZIzj0EAwIwHDEaMBgGA1UEAwwRSGFuIFJp
dmVyIFRlc3QgQ0EwIBcNMjYxMDE3MTMxNTUzWhgPMjEyNjA5MjMxMzE1NTNaMCMx
ITAfBgNVBAMMGHR1cm4uamF5YW5nLWRvbmcuZXhhbXBsZTBZMBMGByqGSM49AgEG
CCqGSM49AwEHA0IABLd+fb/6Dh7v0j8wTq9i9pMngYdBanyRG+Gx0hNVWGPdXG6v
lmzEDNShpSzBykTn2fdUaBUldnyOAWzdNprHF2CjQjBAMB0GA1UdDgQWBBRSzkcf
82FjWxf5FScoX08DsF8reTAfBgNVHSMEGDAWgBSjujTEcYqXXjx+n6wC/MwOL5VK
0TAKBggqhkjOPQQDAgNJADBGAiEA9iM/A6HVmXKQL7XDGgjN7f2wiWkZ6calAR65
i16rYbcCIQDjR0XO8BgjrG6mI7C5NevMDdYCuW4qRPD35tzRvssOYw==
-----END CERTIFICATE-----
PEM
KEY_PEM = <<~PEM
-----BEGIN EC PRIVATE KEY-----
MHcCAQEEIPIRlQfBz7+HavOzW8H69dntBcUZ0MicF3/FxGctM0W1oAoGCCqGSM49
AwEHoUQDQgAEt359v/oOHu/SPzBOr2L2kyeBh0FqfJEb4bHSE1VYY91cbq+WbMQM
1KGlLMHKROfZ91RoFSV2fI4BbN02mscXYA==
-----END EC PRIVATE KEY-----
PEM
CA_PEM = <<~PEM
-----BEGIN CERTIFICATE-----
MIIBjzCCATWgAwIBAgIUI9ic9bX/0AmUyUWTCXiglCPfR0UwCgYIKoZIzj0EAwIw
HDEaMBgGA1UEAwwRSGFuIFJpdmVyIFRlc3QgQ0EwIBcNMjYxMDE3MTMxNTUzWhgP
MjEyNjA5MjMxMzE1NTNaMBwxGjAYBgNVBAMMEUhhbiBSaXZlciBUZXN0IENBMFkw
EwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEE4L0e4gJjpuc16X4tfwznrmlc4D+z3vQ
fGOiB2cJwwEhNaWDNk95IGW5n5WF64ObqEYcFpokFyWur1o4maXi1KNTMFEwHQYD
VR0OBBYEFKO6NMRxipdePH6frAL8zA4vlUrRMB8GA1UdIwQYMBaAFKO6NMRxipde
PH6frAL8zA4vlUrRMA8GA1UdEwEB/wQFMAMBAf8wCgYIKoZIzj0EAwIDSAAwRQIg
XYulJlIdEJaj58GW085QwX6x3q2emzlns3++66sg1bsCIQCx71OOJjZW1fB6A8vh
c9tqElaq1Z6KVZ3MlZ1IgrVQpQ==
-----END CERTIFICATE-----
PEM


CONTEXT = OpenSSL::SSL::SSLContext.new
CONTEXT.add_certificate(OpenSSL::X509::Certificate.new(LEAF_PEM), OpenSSL::PKey.read(KEY_PEM))
STORE = OpenSSL::X509::Store.new
STORE.add_cert(OpenSSL::X509::Certificate.new(CA_PEM))
NAME = "turn.jayang-dong.example"

# One SMTP connection: `mode` is :starttls (offer STARTTLS, upgrade on it),
# :smtps (TLS from the first byte) or :plain (no STARTTLS offered). Returns
# the command lines the client sent, each tagged with the layer it came
# over, and how the session ended.
# The plain socket until TLS starts, then the TLS one.
def say(c, ssl, text)
  if ssl
    ssl.write(text)
  else
    c.write(text)
  end
end

def hear(c, ssl)
  ssl ? ssl.gets : c.gets
end

def serve(server, mode)
  c = server.accept
  ssl = nil
  seen = []
  ended = "closed"
  begin
    if mode == :smtps
      ssl = OpenSSL::SSL::SSLSocket.new(c, CONTEXT)
      ssl.accept
    end
    say(c, ssl, "220 fake ESMTP ready\r\n")
    while (line = hear(c, ssl))
      seen << "#{ssl ? "tls" : "plain"} #{line.chomp}"
      if line.start_with?("EHLO")
        if ssl
          say(c, ssl, "250-fake.example\r\n250 AUTH PLAIN\r\n")
        elsif mode == :starttls
          say(c, ssl, "250-fake.example\r\n250 STARTTLS\r\n")
        else
          say(c, ssl, "250 fake.example\r\n")
        end
      elsif line.start_with?("STARTTLS")
        say(c, ssl, "220 2.0.0 go ahead\r\n")
        ssl = OpenSSL::SSL::SSLSocket.new(c, CONTEXT)
        ssl.accept
      elsif line.start_with?("AUTH PLAIN")
        say(c, ssl, "235 2.7.0 ok\r\n")
      elsif line.start_with?("MAIL") || line.start_with?("RCPT")
        say(c, ssl, "250 2.1.0 ok\r\n")
      elsif line.start_with?("DATA")
        say(c, ssl, "354 go on\r\n")
        while (body = hear(c, ssl))
          break if body == ".\r\n"
        end
        say(c, ssl, "250 2.0.0 queued\r\n")
      elsif line.start_with?("QUIT")
        say(c, ssl, "221 2.0.0 bye\r\n")
        ended = "quit"
        break
      end
    end
  rescue OpenSSL::SSL::SSLError, Errno::ECONNRESET, Errno::EPIPE, EOFError
    # A rejected certificate can end either side of the handshake.
    ended = "handshake failed"
  ensure
    ssl.close if ssl
    c.close unless ssl
  end
  [seen, ended]
end

def deliver(title, mode, host: NAME, trusted: true, tls: false, starttls: :always, user: nil)
  puts "-- #{title}"
  server = TCPServer.new("127.0.0.1", 0)
  t = Thread.new { serve(server, mode) }
  params = trusted ? { cert_store: STORE } : {}
  smtp = Net::SMTP.new("127.0.0.1", server.addr[1], tls: tls, starttls: starttls,
                       tls_hostname: host, ssl_context_params: params)
  smtp.open_timeout = 5
  smtp.read_timeout = 5
  begin
    smtp.start(helo: "client.example", user: user, secret: user ? "s3cr3t" : nil) do |s|
      p s.tls? || s.starttls_always? && s.capable_auth_types == ["PLAIN"]
      res = s.send_message("Subject: hi\r\n\r\nhello\r\n", "a@example.com", "b@example.com")
      puts res.string.chomp
    end
  rescue OpenSSL::SSL::SSLError => e
    puts e.class
  rescue Net::SMTPUnsupportedCommand => e
    puts e.class
    puts e.message
  end
  seen, ended = t.value
  seen.each { |l| puts l }
  puts ended
  server.close
end

deliver("starttls, then AUTH PLAIN over TLS", :starttls, user: "alice")
deliver("smtps", :smtps, tls: true, starttls: false)
deliver("starttls to a certificate the store does not trust", :starttls, trusted: false)
deliver("smtps to a name the certificate does not have", :smtps, host: "wrong.example", tls: true, starttls: false)
deliver("starttls :always to a server without it", :plain)
deliver("starttls :auto to a server without it", :plain, starttls: :auto)
