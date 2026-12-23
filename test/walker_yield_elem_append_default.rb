s = +"s"
w = [s, +"t"]
w2 = [s, +"t"]
class Walker
  def each
    v = yield
    v << "Y"
    v
  end
end
Walker.new.each { w[0] }
Walker.new.each { w2.first }
p w, w2, s
