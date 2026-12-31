# What a frozen class refuses is the builtin's change alone: the program's own method of the name runs, an argument
# runs first, a hook of another module changes nothing, and a stored block checks when it is called.

module Unrelated
  def self.append_features(base) = super
end
module Plain; end
class U; include Unrelated; end
class ClsA; freeze; end
begin
  class ClsA
    include Plain
    puts "continued"
  end
rescue => e
  puts e.class
end

class ClsB
  def self.private(name) = puts(name)
  def self.attr_reader(*names) = puts("own #{names.inspect}")
  freeze
end
class ClsB
  private :x
  attr_reader :a, :b
  puts "after"
end

module Holder
  module Inner; module Deep; def deep = 1; end; end
end
def own(n)
  puts "own #{n}"
  Holder
end
class ClsD; freeze; end
begin
  class ClsD; include own(5)::Inner::Deep; puts "on"; end
rescue => e
  puts e.class
end
begin
  class ClsD; include 1; end
rescue => e
  puts e.class
end
begin
  class ClsD; private attr_reader :pa; end
rescue => e
  puts e.class
end
begin
  class ClsD; private def pd = 1; end
rescue => e
  puts e.class
end

class ClsE; end
pr_e = proc { class ClsE; def b = 2; end }
ClsE.freeze
begin
  pr_e.call
rescue => e
  puts e.class
end

class ClsF; end
2.times do |i|
  begin
    class ClsF; def b = 2; end
    puts "defined"
  rescue => e
    puts e.class
  end
  ClsF.freeze
end

class ClsG; end
ps = []
[1].each { ps << lambda { class ClsG; attr_reader :q; X = 1; end } }
pr_g = proc { class ClsG; X = 2; end }
ClsG.freeze
[ps[0], pr_g].each do |q|
  q.call
rescue => e
  puts e.class
end
p ClsG.const_defined?(:X)

class ClsH
  def self.attr_accessor(*names) = puts("base #{names}")
end
class SubH < ClsH
  freeze
end
class SubH
  attr_accessor :a
  puts "after"
end
