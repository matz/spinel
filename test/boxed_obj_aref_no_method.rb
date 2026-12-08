# `o["k"]` / `o[:k]` on a boxed program object whose class has no `[]`
# raises NoMethodError, as on a typed one; a Struct still answers its member.
class Gadget; end
class Sprocket; end

def pick(i) = i.zero? ? Gadget.new : Sprocket.new

part = pick(0)
begin
  p part["mapping"]
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
begin
  p part[:mapping]
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
p(part["mapping"] || {}) rescue puts "NoMethodError again"

Pt = Struct.new(:x, :y)
def pt_or(i) = i.zero? ? Pt.new(1, 2) : Gadget.new
q = pt_or(0)
p q[:x], q["y"]
