class C
  include Enumerable
  def each
    puts "e1"; yield 1
    puts "e2"; yield 2, 20
    puts "e3"; yield 3
  end
end
C.new.inject { |a, b| puts "inj"; a }
