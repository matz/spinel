# `r.x ||= v` where r is one class of the program's until the types are
# settled, and any value only then (a `new` on a constant defined nowhere
# gives the parameters its arguments late): the call is the reader's and the
# writer's on whatever r holds. It was refused.
begin
  Missing.new(0, "e0")
rescue NameError
  puts "no such constant"
end
class Doc
  attr_accessor :n
end
class Ctx
  attr_accessor :doc, :name

  def initialize(sax = nil, data = nil)
    @sax = sax || Handler::DEFAULT
    @data = sax.nil? ? self : (data || self)
  end

  def run
    @sax.start(@data)
  end
end
class Handler
  def start(ctxt)
    ctxt.doc ||= Doc.new
    ctxt.doc.n = (ctxt.doc.n || 0) + 3
    ctxt.name &&= ctxt.name + "!"
  end
  DEFAULT = new.freeze
end
c = Ctx.new
c.run
p c.doc.n, c.name
d = c.doc
c.name = "a"
c.run
p c.doc.equal?(d), c.doc.n, c.name
