# super in a class's method of the name of a function of Kernel's is that function.
class A
  def puts(*a) = super("own", *a)
  def print(*a) = super("pr", *a, "\n")
  def p(*a) = super(*a)
  def format(f, *a) = super("<" + f + ">", *a)
  def sprintf(*a) = super
  def rand(*a) = super(*a)
  def printf(*a) = super
  def go
    puts 1, 2
    puts
    print 3
    p 4
    p 5, 6
    x = p(7)
    $stdout.puts x.inspect
    $stdout.puts format("%d", 3)
    $stdout.puts sprintf("%03d", 4)
    printf("%d-%d\n", 1, 2)
    $stdout.puts rand(1)
    $stdout.puts rand.class
  end
end
A.new.go

# fixed parameters, a bare super, no arguments; raise and exit
class Bs
  def puts(x) = super
  def p(x) = super()
  def print(x) = super(x, "!\n")
  def raise(*a, **k) = super
  def exit(*a)
    $stdout.puts "bye"
    super
  end
  def go
    puts 1
    $stdout.puts p(3).inspect
    print "a"
    begin
      raise ArgumentError, "z"
    rescue => e
      $stdout.puts e.class, e.message
    end
    begin
      raise "plain"
    rescue => e
      $stdout.puts e.class, e.message
    end
    begin
      raise ArgumentError, "c", cause: RuntimeError.new("why")
    rescue => e
      $stdout.puts e.cause.inspect
    end
    begin
      exit 3
    rescue SystemExit => e
      $stdout.puts e.status
    end
    begin
      exit
    rescue SystemExit => e
      $stdout.puts e.status
    end
    begin
      exit(false)
    rescue SystemExit => e
      $stdout.puts e.status
    end
  end
end
Bs.new.go

# a bare super passes the parameters as they are now
class Rs
  def raise(*a) = super
  def m
    raise ArgumentError, "x"
  end
  def format(f, *a)
    f = "<#{f}>"
    super
  end
  def p(a, b = 5, *c, d) = super
  def go = p(1, 2)
  def go2 = p(1, 2, 3, 4)
  def f = format("%d", 1)
end
begin
  Rs.new.m
rescue => e
  puts e.message
end
Rs.new.go
Rs.new.go2
puts Rs.new.f
