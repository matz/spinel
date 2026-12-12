# A reopened Object#freeze with a block parameter, called on a boxed receiver: the call's block is the parameter,
# nil for a call with none.
class Object
  def freeze(&b)
    puts(b ? "block #{b.call}" : "no block")
    super
  end
end
class K; end
x = [K.new, 1].first.freeze
p x.frozen?, x.class
y = [K.new, 2].first.freeze { 5 }
p y.frozen?
z = ["s", K.new].first.freeze { 6 }
p z.frozen?
w = [3, K.new].first.freeze
p w
pr = proc { 8 }
v = [K.new, 4].last.freeze(&pr)
p v
