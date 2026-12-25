# spinel: int64
class H
  def hash; 1; end
  remove_method :hash
end
p({H.new=>1}.size)
p H.new.hash == H.new.hash
