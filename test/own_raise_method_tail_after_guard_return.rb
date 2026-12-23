class Runner
  def raise(*a) = :mine
  def go2(c)
    return 5 if c
    raise "never"
  end
end
p Runner.new.go2(false)
