module Hook
  def method(n)
    puts "Hook#method #{n}"
    super
  end
end
class H; include Hook; def keep(x) = x * 4; end
p H.new.method(:keep).call(2)
