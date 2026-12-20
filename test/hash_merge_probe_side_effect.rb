class Key
  def initialize
    @count = 0
  end
  def hash
    173411
  end
  def eql?(other)
    @count += 1
    if @count <= 66
      if @count.odd?
        $dst[:other] = 1
      else
        $dst.delete(:other)
      end
      false
    else
      true
    end
  end
end
$dst = {Key.new => 1}
$dst.update({Key.new => 2}) { |_, old, value| p :conflict; old + value }
p $dst.values
