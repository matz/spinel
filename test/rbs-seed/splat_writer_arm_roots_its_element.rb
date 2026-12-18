# A Symbol read out of an Array, sent by to_proc with its arguments splatted,
# reaches a def writer beside an attr writer whose field the seed holds as a
# String handle: the attr arm roots the splat's element temp, not the
# expression that reads it (the C took the address of an rvalue).
class SpwResp
  def initialize
    @body = +""
  end
  attr_accessor :body

  def add(s)
    @body << s
  end
end

class SpwRow
  attr_reader :body

  def body=(v)
    @body = v
  end
end

names = [:body=, :to_s]
pr = names[ARGV.size].to_proc
o = ARGV.empty? ? SpwResp.new : SpwRow.new
SpwRow.new.body = 1
pr.call(o, ARGV.size > 1 ? 1 : +"x")
o.add("y") if o.is_a?(SpwResp)
p o.body
