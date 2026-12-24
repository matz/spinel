class U
  def nil?; "U:nil?"; end
end
[U.new, 5].each { |x| puts x.nil?.inspect }
