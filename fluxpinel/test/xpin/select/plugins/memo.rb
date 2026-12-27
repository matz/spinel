# The interpreter runs this file; bin/memo.rb loads it.
module Memo
  def user = @user ||= "user of #{path}"
end

class Request
  include Memo
end

Request.run("/a") do
  # a variable that the compiled class does not name
  p [instance_variable_defined?(:@user), instance_variable_get(:@user), @user]
  p [user, user.equal?(user), @user]
  @count = (@count || 0) + 1
  @count += 1
  @none = nil
  p [@count, instance_variable_defined?(:@none), instance_variable_defined?(:@count)]
  p instance_variables
  # the variables of the compiled class stay as they are
  p [path, status, instance_variable_get(:@status)]
  p [remove_instance_variable(:@user), instance_variable_defined?(:@user), instance_variables]
  p user
  instance_variable_set(:@late, [1, { "k" => :v }])
  GC.start
  p [@late, instance_variable_get(:@late)]
  p((remove_instance_variable(:@gone) rescue $!.class))
  p((dup.freeze.instance_variable_set(:@z, 1) rescue $!.class))
end

# each object has its own variables
a = Request.new("/x")
b = Request.new("/y")
a.instance_variable_set(:@tag, :a)
p [a.instance_variable_get(:@tag), b.instance_variable_get(:@tag), b.instance_variables]
p [a.user, b.user]
