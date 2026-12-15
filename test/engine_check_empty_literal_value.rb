# A conditional whose predicate the compiler settles (an engine check,
# a defined? of a constant), used as a value, whose live arm is an empty
# [] or {}: the value is that empty container, not nil.
LIST = [1, 2]

a = RUBY_ENGINE != "jruby" ? [] : [1, 2]
p a
b = RUBY_ENGINE != "jruby" ? {} : {a: 1}
p b
c = RUBY_ENGINE != "jruby" ? Array.new : [1, 2]
p c
d = RUBY_ENGINE != "jruby" ? Hash.new : {a: 1}
p d
e = if RUBY_ENGINE != "jruby" then [] else [1, 2] end
p e
f = RUBY_ENGINE == "jruby" ? [1, 2] : []
p f
g = unless RUBY_ENGINE == "jruby" then [] else [1, 2] end
p g
(RUBY_ENGINE != "jruby" ? [] : LIST).each { |x| p x }
p((RUBY_ENGINE != "jruby" ? [] : LIST).size)

def m = RUBY_ENGINE != "jruby" ? [] : ["x"]
p m

h = RUBY_ENGINE != "jruby" ? [] : [1, 2]
h << 3
p h
k = RUBY_ENGINE != "jruby" ? {} : {a: 1}
k[:z] = 1
p k
p(RUBY_ENGINE != "jruby" ? [] : [1, 2])
p(defined?(String) ? [] : [1, 2])
p(defined?(String) ? {} : {a: 1})

# a live arm of several statements
n = if RUBY_ENGINE != "jruby"
  t = 1
  []
else
  [t]
end
p n

# a non-empty live arm is unchanged
x = RUBY_ENGINE != "jruby" ? [1] : [1, 2]
p x
y = RUBY_ENGINE != "jruby" ? "a" : "b"
p y
