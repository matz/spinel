def show(n)
  begin
    p n.inspect((puts "base"; 2))
  rescue => e
    p e.class
  end
  begin
    p n.inspect(nil)
  rescue => e
    p e.class
  end
  begin
    p n.inspect((puts "a"; 1), (puts "b"; 2))
  rescue => e
    p e.class
  end
end

def run(k)
  n = k == 0 ? nil : 7
  show(n)
  p 255.inspect(16)
  begin
    p [7, "7"][k].inspect(2)
  rescue => e
    p e.class
  end
end

run(ARGV.size)
run(ARGV.size + 1)

def nullable_base(k)
  r = k == 0 ? nil : 7
  a = k == 0 ? nil : 2
  begin
    p r.inspect(a)
  rescue => e
    p e.class
  end
  begin
    p 7.inspect(a)
  rescue => e
    p e.class
  end
  begin
    p r.to_s((puts "val"; :bad))
  rescue => e
    p e.class
  end
end
nullable_base(ARGV.size)
nullable_base(ARGV.size + 1)

class RadixPrinter
  def inspect(base)
    "custom"
  end
end
def inspect_base(k)
  n = [3, "3", RadixPrinter.new][k]
  log = []
  r = begin
    n.inspect((log << :base; nil))
  rescue => e
    e.class.name.to_sym
  end
  p [r, log]
end
inspect_base(ARGV.size)
inspect_base(ARGV.size + 1)
inspect_base(ARGV.size + 2)
