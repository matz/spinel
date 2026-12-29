require "json"

class Exception
  def to_json(*) = 42
end

class E1 < StandardError
  private
  def to_json(*) = "e1"
end

class E2 < StandardError
end

class E2Direct < Exception
end

class E3 < E1
end

class E4 < StandardError
  undef to_json
end

class E5 < StandardError
  protected
  def to_json(*) = "e5"
end

class E6 < StandardError
  def to_json(*) = '"e6"'
end

class E7 < StandardError
  private :to_json
end

[E1.new("b"), E2.new("d"), E2Direct.new("x"), E3.new("e"), E4.new("f"), E5.new("g"), E6.new("h"), E7.new("i"), StandardError.new("s")].each do |ex|
  begin
    p [ex.class, :ary, [ex].to_json]
  rescue => e
    p [ex.class, :ary_err, e.class, e.message]
  end
  begin
    p [ex.class, :gen, JSON.generate([ex])]
  rescue => e
    p [ex.class, :gen_err, e.class, e.message]
  end
end
