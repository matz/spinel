# Kernel#catch with a block argument: the callable gets the tag, and catch
# answers its value or what a throw gives; without a block, LocalJumpError.
def forward(tag, &b) = catch(tag, &b)
def anonymous(tag, &) = catch(tag, &)
def untagged(&b) = catch(&b)
def splat(tag, &b) = catch(*[tag], &b)
def on_kernel(tag, &b) = Kernel.catch(tag, &b)
def sent(tag, &b) = send(:catch, tag, &b)

def kept(tag, &b)
  r = catch(tag, &b)
  [r]
end

p forward(:a) { throw :a, 3 }
p forward(:a) { 7 }
p forward("tag") { |t| t + "s" }
p forward(1) { |t| t + 1 }
p forward(:a) { catch(:b) { throw :a, "out" }; 1 }
p anonymous(:a) { throw :a, 3 }
p untagged { |t| throw t, 5 }
p untagged { 6 }
p splat(:a) { throw :a, 3 }
p on_kernel(:a) { throw :a, 4 }
p sent(:a) { throw :a, 5 }
p kept(:a) { throw :a }
p kept(:a) { 7 }

def returning
  forward(:a) { return 9 }
  1
end
p returning

def breaking(tag, &b)
  catch(tag, &b)
  1
end
p breaking(:a) { break 9 }

pr = proc { |t| throw t, 4 }
p catch(:a, &pr), catch(&pr)
la = ->(t) { throw t, [1, 2] }
p catch(:a, &la)
none = -> { 1 }
begin
  catch(:a, &none)
rescue ArgumentError => e
  puts e.message
end
mixed = [proc { throw :a, 3 }, 1][0]
p catch(:a, &mixed)
p catch(:a, &:to_s)

def thrower(t) = throw(t, 8)
p catch(:a, &method(:thrower))

def no_block
  yield
rescue LocalJumpError => e
  puts e.message
end
no_block { catch(:a) }
no_block { catch }
no_block { forward(:a) }
no_block { catch(:a, &nil) }
gone = nil
no_block { catch(:a, &gone) }

class Own
  def catch(*a, &b) = [:own, a, b.call]
  def run(&b) = catch(:x, &b)
end
p Own.new.run { 4 }

i = 0
def looped(&b) = loop(&b)
p looped { i += 1; break i if i > 2 }
p looped { raise StopIteration }
