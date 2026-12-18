A = Array

def read_default(items = (Array.new))
  p items.size
end

def read_hash(h = (Hash.new))
  p h.size
end

def check
  begin
    p A.new
  rescue NoMethodError => e
    puts e.message
  end
  begin
    (1..2).step(A.new) { |i| p i }
  rescue NoMethodError, TypeError => e
    puts e.message
  end
  begin
    read_default
  rescue NoMethodError => e
    puts e.message
  end
  begin
    read_hash
  rescue NoMethodError => e
    puts e.message
  end
  begin
    Hash.new(&1)
  rescue TypeError => e
    puts e.message
  end
end

check
class Array
  private_class_method :new
end
class Hash
  private_class_method :new
end
check
