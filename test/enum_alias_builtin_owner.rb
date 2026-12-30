# Builtin receiver methods (and alias chains on reopened builtins) take
# precedence over a bare alias in reopened Enumerable, and respond_to? probes
# for the aliased name match CRuby.

class Array
  def own_val = :arr
  alias mid_val own_val
  alias chain_val mid_val
  alias rebind_a own_val
  alias rebind_b rebind_a
  alias rebind_a each_entry
  alias len2 length
  alias zz sum
  alias yy zz
  alias zz yy
end

module Enumerable
  alias chain_val select
  alias rebind_b select
  alias len2 count
  alias zz count
  alias size count
  alias length count
  alias sum count
  alias min count
  alias reverse_each count
  alias select2 select
end

class HostScopeLocal
  def self.setup
    marker = 7
    a = [1, 2]
    define_method(:run) { marker }
    a.sum
  end
end

class ChildScopeLocal
  def self.setup
    marker = 7
    define_method(:run) do
      a = [1, 2]
      [marker, a.sum]
    end
  end
  setup
end

def read_size(x) = x.size
def probe_sel(x) = x.respond_to?(:select2)

a = [1, 2, 3]
h = { a: 1, b: 2 }
r = 1..4
e = [10, 20].each

p [1].chain_val
p [1].rebind_b
p [1, 2].len2
p [1, 2, 3].zz
p [1].size
p a.size
p read_size(a)
p a.length
p a.sum
p({ a: 1 }.size)
p h.size
p read_size(h)
p((1..3).size)
p r.size
p read_size(r)
p r.min
p e.size
p [1].respond_to?(:select2)
p a.respond_to?(:select2)
p probe_sel([1])
p probe_sel(h)
rev = []
p((1..3).reverse_each { |n| rev << n })
p rev
p HostScopeLocal.setup
p HostScopeLocal.new.run
p ChildScopeLocal.new.run
