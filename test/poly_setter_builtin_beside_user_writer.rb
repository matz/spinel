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
