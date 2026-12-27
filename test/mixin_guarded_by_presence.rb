# A mixin guarded by the module's presence (`if defined?(M)`, `rescue
# NameError`) is the body's own where the module is there, and none where not.
module M; def m = :m; end
module N; def n = :n; end

module T1; extend M if defined?(M); end
module T2; begin; extend M; rescue NameError; end; end
class T3; begin; extend M; rescue NameError; end; end
p T1.m, T2.m, T3.m, T2.is_a?(M), T3.respond_to?(:m)

# a module that mixes one in, read through an extend and by reflection
module U1; include M if defined?(M); extend self; end
module U2; begin; include M; rescue NameError; end; end
module U3; include M, N if defined?(M) && defined?(N); end
class A1; extend U2; end
class A2; extend U3; end
class A3; include U2; end
p U1.m, A1.m, A2.m, A2.n, A3.new.m
p U2.instance_methods, U3.instance_methods.sort, U2.ancestors

# in `class << self`, a prepend, a module built by a call
module V1; class << self; begin; include M; rescue NameError; end; end; end
class V2; def m = :own; begin; prepend M; rescue NameError; end; end
Made = Module.new do
  def made = :made
end
module V3; begin; extend Made; rescue NameError; end; end
p V1.m, V2.new.m, V3.made

# what stands beside the mixin stays
module W1
  if defined?(M)
    extend M
    def self.k = 1
  else
    def self.k = 2
  end
  begin
    extend N
    puts "ahead"
    include Nope
    puts "not reached"
  rescue NameError => e
    puts e.message
  ensure
    puts "ensure"
  end
end
p W1.k, W1.m, W1.n, W1.include?(M)

# names of other scopes
module O
  module M; def m = :inner; end
  module X; extend M if defined?(M); end
  module Y; begin; extend M; rescue NameError; end; end
end
module O
  module Z; begin; extend M; rescue NameError; end; end
end
module X1; extend O::M if defined?(O::M); end
module X2; begin; extend ::O::M; rescue NameError; end; end
p O::X.m, O::Y.m, O::Z.m, X1.m, X2.m

# not there: later, never, or under a condition that fails
module Q1
  extend Later if defined?(Later)
  begin
    extend Later
  rescue NameError => e
    puts e.message
  end
end
module Later; def later = 1; end
module Never; def never = 1; end if ARGV.size > 5
module Q2; extend Never if defined?(Never); end
p Q1.respond_to?(:later)
begin
  Q2.never
rescue NoMethodError
  puts "no never"
end

# a superclass or a module mixed in is asked for a constant ahead of the top level
module Outer; module X; def x = :x; end; end
class HasOuter; module Outer; end; end
module MixOuter; module Outer; end; end
class R1 < HasOuter; extend Outer::X if defined?(Outer::X); end
class R2; include MixOuter; extend Outer::X if defined?(Outer::X); end
class R3 < HasOuter
  begin
    extend Outer::X
  rescue NameError => e
    puts e.message
  end
end
class R4 < HasOuter; extend ::Outer::X if defined?(::Outer::X); end
p R1.respond_to?(:x), R2.respond_to?(:x), R3.respond_to?(:x), R4.x
