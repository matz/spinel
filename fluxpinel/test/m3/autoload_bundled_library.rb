# A library that comes with Ruby and not from a directory of $LOAD_PATH: its
# file can require files that open the module of a pending autoload.
autoload :OpenSSL, "openssl"
autoload :Shellwords, "shellwords"
require "openssl"
p defined?(OpenSSL), OpenSSL::Digest.name
p autoload?(:OpenSSL), autoload?(:Shellwords)
p Shellwords.split("a 'b c'")
require "shellwords"
p autoload?(:Shellwords)
autoload :OtherShell, "shellwords"
autoload :OtherRb, "shellwords.rb"
p autoload?(:OtherShell), autoload?(:OtherRb)
require "delegate"
autoload :OtherDelegate, "delegate"
p autoload?(:OtherDelegate)
