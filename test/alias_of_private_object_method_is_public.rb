class Object
  private def pp2 = 1
  alias pub_pp2 pp2
end
begin; p 3.pub_pp2; rescue NoMethodError => e; puts "NME"; end
