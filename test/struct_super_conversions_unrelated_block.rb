# A to_h with a block on an Array or a Hash runs the builtin's to_h, so it does
# not stop a Struct's own to_h from reaching Struct#to_h through super.
S = Struct.new(:x) do
  def to_h
    super.merge(y: 2)
  end
end

p S.new(1).to_h
p [1, 2].to_h { |v| [v, v * 10] }
pairs = { a: 1 }
p pairs.to_h { |k, v| [v, k] }

# Asking whether the override exists, or sending its name with no block, is
# no way for a block to reach it.
W = Struct.new(:x) do
  def to_h
    super
  end
end

p W.new(1).to_h
p W.new(1).respond_to?(:to_h)
p W.new(1).send(:to_h)

# `...` forwarding with no block anywhere keeps the conversion.
G = Struct.new(:x) do
  def to_h
    super
  end
end

def plain_fwd(obj, ...) = obj.to_h(...)
p plain_fwd(G.new(1))

# Nor does a chain of `...` forwarding that no call gives a block at its entry.
K = Struct.new(:x) do
  def to_h
    super
  end
end

def chained_fwd(obj, ...) = obj.to_h(...)
def chain_entry(...) = chained_fwd(...)
p chain_entry(K.new(1))

# A deep chain that forwards `...` to the method below it at two calls on
# every level, with no block at its entry: each method is looked at once.
D = Struct.new(:x) do
  def to_h
    super
  end
end

def wide0(obj, ...) = obj.to_h(...)
def wide1(obj, ...) = obj.nil? ? wide0(obj, ...) : wide0(obj, ...)
def wide2(obj, ...) = obj.nil? ? wide1(obj, ...) : wide1(obj, ...)
def wide3(obj, ...) = obj.nil? ? wide2(obj, ...) : wide2(obj, ...)
def wide4(obj, ...) = obj.nil? ? wide3(obj, ...) : wide3(obj, ...)
def wide5(obj, ...) = obj.nil? ? wide4(obj, ...) : wide4(obj, ...)
def wide6(obj, ...) = obj.nil? ? wide5(obj, ...) : wide5(obj, ...)
def wide7(obj, ...) = obj.nil? ? wide6(obj, ...) : wide6(obj, ...)
def wide8(obj, ...) = obj.nil? ? wide7(obj, ...) : wide7(obj, ...)
def wide9(obj, ...) = obj.nil? ? wide8(obj, ...) : wide8(obj, ...)
def wide10(obj, ...) = obj.nil? ? wide9(obj, ...) : wide9(obj, ...)
def wide11(obj, ...) = obj.nil? ? wide10(obj, ...) : wide10(obj, ...)
def wide12(obj, ...) = obj.nil? ? wide11(obj, ...) : wide11(obj, ...)
def wide13(obj, ...) = obj.nil? ? wide12(obj, ...) : wide12(obj, ...)
def wide14(obj, ...) = obj.nil? ? wide13(obj, ...) : wide13(obj, ...)
def wide15(obj, ...) = obj.nil? ? wide14(obj, ...) : wide14(obj, ...)
def wide16(obj, ...) = obj.nil? ? wide15(obj, ...) : wide15(obj, ...)
def wide17(obj, ...) = obj.nil? ? wide16(obj, ...) : wide16(obj, ...)
def wide18(obj, ...) = obj.nil? ? wide17(obj, ...) : wide17(obj, ...)
def wide19(obj, ...) = obj.nil? ? wide18(obj, ...) : wide18(obj, ...)
def wide20(obj, ...) = obj.nil? ? wide19(obj, ...) : wide19(obj, ...)
def wide21(obj, ...) = obj.nil? ? wide20(obj, ...) : wide20(obj, ...)
def wide22(obj, ...) = obj.nil? ? wide21(obj, ...) : wide21(obj, ...)
def wide23(obj, ...) = obj.nil? ? wide22(obj, ...) : wide22(obj, ...)
def wide24(obj, ...) = obj.nil? ? wide23(obj, ...) : wide23(obj, ...)
p wide24(D.new(1))
