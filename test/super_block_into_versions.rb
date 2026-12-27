# A super hands its method's block to whichever version of the method above is
# live, also where only an earlier version takes one, and a version's yield
# answers what the block of each call does.
def try = p((yield rescue $!.class))

class Yielding
  def m(a = 1) = [a, block_given? ? yield : 0]
end
class SubYielding < Yielding
  def m(a = 1) = [:sub, super]
end
x = SubYielding.new
try { x.m }
try { x.m(9) { 5 } }
try { x.m(9) { "five" } }
try { x.m(9) { nil } }
class Yielding
  def m(a = 1) = [:two, a]
end
try { x.m(9) { 5 } }

class Keeps
  def m(a = 1, &b) = [a, b ? b.call : 0]
end
class SubKeeps < Keeps
  def m(a = 1) = [:sub, super]
end
x = SubKeeps.new
try { x.m(9) { 5 } }
class Keeps
  def m(a = 1) = [:two, a]
end
try { x.m(9) { 5 } }

# `...` hands on the arguments, the keywords and the block
class Parent
  def m(a = 1, k: 2, &b) = [:parent, a, k, b&.call]
end
class Own < Parent
  def m(a = 1, k: 2) = "#{a} #{k} #{block_given? ? yield : 0}"
end
class SubOwn < Own
  def m(...) = [:sub, super(...)]
end
x = SubOwn.new
try { x.m }
try { x.m(7, k: 8) }
try { x.m(9) { "five" } }
class Own
  remove_method :m
end
try { x.m }
try { x.m(7, k: 8) }
try { x.m(9) { "five" } }
class Parent
  undef_method :m
end
try { x.m(9) { "five" } }

# no caller passes a block, yet the version yields
class Unused
  def m(a = 1, k: 2) = [a, block_given? ? yield : 0]
end
class SubUnused < Unused
  def m(a = 1, k: 2) = [1, 2].map { defined?(super) }
end
x = SubUnused.new
try { x.m }
class Unused
  undef_method :m
end
try { x.m }
