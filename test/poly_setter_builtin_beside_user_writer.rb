# A setter on a boxed receiver when a class of the program has a writer of
# that name (`attr_accessor :default`): a Hash still takes Hash#default=
# (ActiveSupport's Hash#slice! sets it on what slice answers), and a value
# with neither raises NoMethodError.
class Opt; attr_accessor :default; end
def set(x, v)
  x.default = v
  x
end
p set(Opt.new, 1).default
h = set({ a: 1 }, 0)
p h[:a], h[:zz]
class Hash
  def slice!(*keys)
    omit = slice(*self.keys - keys)
    hash = slice(*keys)
    hash.default = default
    replace(hash)
    omit
  end
end
opts = Hash.new(:none).merge(presence: true, if: :x)
p opts.slice!(:if), opts, opts[:missing]
begin
  set(1, 2)
rescue NoMethodError => e
  puts e.message
end
# a value a collection could take, held from its making until the Hash's
# general form is built and the setter stores it
def set_proc(x)
  x.default = proc { |k| "miss #{k}" }
  x
end
def set_arr(x)
  x.default = [1, 2]
  x
end
hp = set_proc({ a: 1 })
3000.times { |i| "s#{i}" * 4 }
p hp[:zz].call(:zz), set_arr({})[:q]
p set_proc(Opt.new).default.call(1), set_arr(Opt.new).default
# a small immutable object with a String field (the by-value layout's
# candidate; stored into a Hash, it keeps the pointer layout)
class Tag
  attr_reader :s
  def initialize = @s = "lit"
end
def set_tag(x)
  x.default = Tag.new
  x
end
p set_tag({ a: 1 })[:zz].s, set_tag(Opt.new).default.s
# a Hash with a default proc: the setter replaces it, so a miss answers the value
hp = Hash.new { |hh, k| "proc #{k}" }
hp[:a] = 1
set(hp, :none)
p hp[:zz], hp.default_proc
