module Words
  def private_class_method(*n)
    p :called
  end
end
R = Struct.new(:x)
class << R
  alias saved []
end
$flag = !ARGV.empty?
class R
  extend Words if $flag
  private_class_method :saved
end
begin
  p R.saved(1).x
rescue NoMethodError => e
  p e.name
end
