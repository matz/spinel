class Symbol
  def index(x); "my-index"; end
  def <(o); "my-lt"; end
  def count(x); "my-count"; end
end
a = :apple
puts a.index("p")
puts(a < :b)
puts a.count("p")
