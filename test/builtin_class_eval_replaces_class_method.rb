class Array
  def install_marker
    Array.class_eval { def self.try_convert(x) = [99] }
  end
end
p Array.try_convert([1])
[].install_marker unless ARGV.empty?
p Array.try_convert([1])
[].install_marker
p Array.try_convert([1])
