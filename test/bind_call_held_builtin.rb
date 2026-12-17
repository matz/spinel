class Custom
  def what = :custom
end
u = String.instance_method(:size)
u = Custom.instance_method(:what) unless ARGV.empty?
p u.bind_call("abc")
u = Custom.instance_method(:what)
p u.bind_call(Custom.new)
