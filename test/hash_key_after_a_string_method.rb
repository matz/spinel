# A key a String method was called on is not nil once the call returns: nil has none of them. A key
# the call did not prove, or that is written after it, may still be nil, and the Hash holds it.
class Row < Array
  def join(sep = "; ") = super
end
KINDS = Hash.new(Array).update({ "cookie" => Row })

def fields(raw)
  header = Hash.new([].freeze)
  field = nil
  raw.each_line do |line|
    case line
    when /^([A-Za-z]+):(.*)\n/
      field, value = $1, $2
      field.downcase!
      header[field] = KINDS[field].new unless header.has_key?(field)
      header[field] << value
    when /^ +(.*)\n/
      raise "no field" unless field
      header[field][-1] << " " << $1
    end
  end
  header.each { |_, vs| vs.each { |v| v.strip! } }
  header
end
got = fields("Cookie: b\nA:c\n d\ncookie: e\n")
p got, got["cookie"].join, got["a"].class, got["none"]
begin
  fields(" x\n")
rescue => e
  p e.message
end

def ensured(words)
  h = {}
  w = nil
  words.each do |x|
    w = x
    begin
      w.downcase!
    rescue NoMethodError
      p :raised
    ensure
      h[w] = 1
    end
  end
  h
end
p ensured([+"A", nil])

def modified(words)
  h = {}
  w = nil
  words.each do |x|
    w = x
    w.strip! rescue p(:raised)
    h[w] = 2
  end
  h
end
p modified([+" b ", nil])

def written_after(words)
  h = {}
  w = nil
  words.each do |x|
    w = x
    w.upcase!
    w = nil if w == "B"
    h[w] = 3
  end
  h
end
p written_after([+"a", +"b"])

def safe(words)
  h = {}
  w = nil
  words.each { |x| w = x; w&.upcase!; h[w] = 4 }
  h
end
p safe([+"a", nil])

def written_by_a_call(words)
  h = {}
  w = nil
  clear = -> { w = nil }
  words.each { |x| w = x; w.upcase!; clear.call; h[w] = 5 }
  h
end
p written_by_a_call([+"a"])

def written_in_the_value(words)
  h = {}
  w = nil
  words.each { |x| w = x; w.upcase!; h[w] = (w = nil; 6); h[w] = 7 }
  h
end
p written_in_the_value([+"a"])

def raises(words)
  h = {}
  w = nil
  words.each { |x| w = x; w.chomp!; h[w] = 8 }
  h
rescue NoMethodError => e
  [h, e.message]
end
p raises([+"a\n", nil])
