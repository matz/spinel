# x.method(:name) with a literal name raises NameError for a boxed exception
# or a plain Object that has no method of the name, as CRuby does, and
# answers the Method where it has one
x = [RuntimeError.new("e"), 1][ARGV.size]
begin; p x.method(:sec); rescue NameError => e; p e.class, e.message; end
begin; p x.public_method(:sec); rescue NameError => e; p e.class, e.message; end
p x.method(:message).call
k = [KeyError.new("k", receiver: { a: 1 }, key: :a), 1][ARGV.size]
p k.method(:key).call
begin; p k.method(:sec); rescue NameError => e; p e.class, e.message; end
o = [Object.new, 1][ARGV.size]
begin; p o.method(:sec); rescue NameError => e; p e.class, e.message; end
p o.method(:frozen?).call
t = [Time.at(0).utc, 1][ARGV.size]
p t.method(:sec).call
