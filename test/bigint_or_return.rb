class BigBox
  def set_big
    @b = 10 ** 30
  end

  def check_or
    v = @b || (return :was_nil)
    v
  end

  def check_and
    v = @b && (return :was_big)
    v
  end
end

box = BigBox.new
puts box.check_or.inspect
puts box.check_and.inspect
box.set_big
puts box.check_or.inspect
puts box.check_and.inspect
