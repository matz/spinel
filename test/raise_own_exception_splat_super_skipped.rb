class B < StandardError
  def self.exception(*a)
    puts "B.exception #{a.inspect}"
    super(*a.map(&:upcase))
  end
end
begin; raise B, "bb"; rescue => e; p [e.class, e.message]; end
