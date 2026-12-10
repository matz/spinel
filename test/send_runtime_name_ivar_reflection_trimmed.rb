class Box
  def initialize; @v = 5; end
end

b = Box.new
p b.public_send("instance_variable_get\n".chomp, :@v)
