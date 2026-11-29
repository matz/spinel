# byteindex / byterindex whose needle is a String or a Regexp by turns: the
# call answers the byte offset (or nil), assigned and in a branch, as when
# the needle is one or the other.
class LineReader
  def initialize(data)
    @data = data
    @at = 0
  end

  def gets(sep = $/, limit = nil)
    if sep.is_a?(Integer)
      limit = sep
      sep = $/
    end
    return nil if @at >= @data.bytesize
    if sep.nil?
      e = @data.bytesize
    else
      i = @data.byteindex(sep, @at)
      e = i ? i + sep.bytesize : @data.bytesize
    end
    e = @at + limit if limit && limit >= 0 && @at + limit < e
    line = @data.byteslice(@at, e - @at)
    @at = e
    line
  end
end

r = LineReader.new("ab\ncd;ef\ngh")
p r.gets
p r.gets(";")
p r.gets(2)
p r.gets(nil)
p r.gets

def find(d, sep, at)
  i = d.byteindex(sep, at)
  i ? i + 1 : -1
end
p find("a\nb\nc", "\n", 2)
p find("a\nb\nc", /b/, 0)
p find("a\nb\nc", "z", 0)

def last(d, sep) = d.byterindex(sep)
p last("ab\ncd\n", "\n")
p last("ab\ncd\n", /c/)
p last("ab\ncd\n", "z")

def needle_of(d, sep)
  d.byteindex(sep)
rescue TypeError => e
  e.message
end
p needle_of("ab", 1)
p needle_of("ab", "b")
