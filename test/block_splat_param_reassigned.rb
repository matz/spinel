# A block's splat parameter that the block assigns something else than an
# Array, over an array whose elements are found to be Arrays only after the
# first look at the block: the variable stayed an Array, so a String became
# [] and an Integer was refused.
def pieces(n)
  out = []
  out << [:text, "x"] if n > 1
  out << [:array, "a"]
  out << [:slice, "b", "1:2"] if n > 2
  out
end

def gen(n)
  pieces(n).map do |type, *content|
    content = content.length == 1 ? content.first : content
    case type
    when :array then "arr(#{content.inspect})"
    when :slice
      from, len = content[1].split(":", 2)
      "slice(#{content[0].inspect}, #{from.inspect}, #{len.inspect})"
    else "text(#{content})"
    end
  end
end
p gen(1), gen(2), gen(3)

p(pieces(3).map { |t, *c| c = c.first if c.length == 1; c })
p(pieces(3).map { |t, *c| c = 5 if c.length == 1; c })
p(pieces(3).map { |t, *c| c = nil if c.length == 1; [t, c] })
p(pieces(3).map { |t, a, *c| c = a if c.empty?; c })
p(pieces(3).map { |*c, z| c = c.size; [c, z] })
p(pieces(3).map { |t, o = 1, *c| c = o if c.empty?; c })
pieces(3).each { |t, *c| c = c.join("-"); puts c }
pieces(3).each_with_index { |(t, *c), i| c = i if c.length == 1; p c }
p(pieces(3).select { |t, *c| c = c.last; c == "a" })

# one that stays an Array
p(pieces(3).map { |t, *c| c = c.reverse; c << t; c })
p(pieces(3).map { |t, *c| c += ["z"]; c.size })

# the name used by two blocks of one method, and by the method
def two
  c = "mine"
  a = pieces(2).map { |t, *d| d = d.first; d }
  b = pieces(2).map { |*d| d }
  [a, b, c]
end
p two
