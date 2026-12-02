# A block's return leaves its method through a method that yields inside
# begin/ensure, where the method's other return has another type.
class Buffer
  def self.scoped
    ptr = new
    return ptr unless block_given?
    begin
      yield ptr
    ensure
      ptr.finish
    end
  end

  def finish
    @released = true
    nil
  end

  def released? = @released
end

def sym_or_int(flag)
  return 7 if flag
  Buffer.scoped { return :left }
end

def str_or_int(flag)
  return 7 if flag
  Buffer.scoped { return "str" }
end

def int_or_sym(flag)
  return :sym if flag
  Buffer.scoped { return 42 }
end

def float_or_str(flag)
  return "s" if flag
  Buffer.scoped { return 1.5 }
end

def buf_or_int(flag)
  return 3 if flag
  Buffer.scoped { |b| return b }
end

def nested(flag)
  return 7 if flag
  begin
    Buffer.scoped { return :inner }
  ensure
    puts "outer ensure"
  end
end

def sym_or_nil(flag)
  return nil if flag
  Buffer.scoped { return :x }
end

p sym_or_int(false), sym_or_int(true)
p str_or_int(false), str_or_int(true)
p int_or_sym(false), int_or_sym(true)
p float_or_str(false), float_or_str(true)
r = buf_or_int(false)
p r.class, r.released?, buf_or_int(true)
p nested(false), nested(true)
p sym_or_nil(false), sym_or_nil(true)
