class I
  def sec = :i_sec
  send(:private, :sec)
end
begin; p I.new.sec; rescue NoMethodError; puts "NME"; end
