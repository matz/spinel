# A recursion 200 calls deep, on the stack of an external Enumerator and of a
# Thread, through a method that holds the only call of its kind on a value of
# several classes: once a call, and in a loop.
class Text
  def render_opening_line(depth, out)
    pad = "  " * (depth % 3)
    parts = [pad, "text", depth.to_s]
    opts = { "k" => parts.join(" ") }
    line = opts["k"] + "!"
    out << line
    line.size
  end
  def close_the_open_line(depth, out)
    tail = ["/text", depth.to_s]
    line = tail.join(":")
    out << line
    line.size
  end
end
class Group
  def render_opening_line(depth, out)
    name = "group#{depth}"
    marks = [name, name.upcase]
    seen = { "g" => marks }
    line = seen["g"].join("|")
    out << line
    line.size
  end
  def close_the_open_line(depth, out)
    marks = ["/group", depth.to_s]
    line = marks.reverse.join(":")
    out << line
    line.size
  end
end
class Image
  def render_opening_line(depth, out)
    src = "img-#{depth}.png"
    attrs = { "src" => src, "alt" => src.reverse }
    line = attrs.map { |k, v| "#{k}=#{v}" }.join(" ")
    out << line
    line.size
  end
  def close_the_open_line(depth, out)
    attrs = ["/img", depth.to_s, "."]
    line = attrs.join
    out << line
    line.size
  end
end
class Node
  attr_reader :kind, :child
  def initialize(kind, child) = (@kind, @child = kind, child)
end

def walk_once(node, depth, out)
  return depth unless node
  node.kind.render_opening_line(depth, out)
  walk_once(node.child, depth + 1, out) + 1
end
def walk_in_loop(node, depth, out)
  return depth unless node
  2.times { |i| node.kind.close_the_open_line(depth + i, out) }
  walk_in_loop(node.child, depth + 1, out) + 1
end

KINDS = [Text.new, Group.new, Image.new]
list = nil
200.times { |i| list = Node.new(KINDS[i % 3], list) }

e = Enumerator.new do |y|
  out = []
  y << walk_once(list, 0, out)
  y << walk_in_loop(list, 0, out)
  y << out.sum(&:size)
end
p e.next, e.next, e.next
p Thread.new { out = []; [walk_once(list, 0, out), walk_in_loop(list, 0, out), out.size] }.value
