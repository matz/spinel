class S3 < String
  def upcase = "mine"
end
p S3.new("q").method(:upcase).super_method.class
