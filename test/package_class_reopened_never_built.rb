# A package's class named by a subclass alone, no instance of it made.
require "net/http"

module Tagged
  def tag = 1
end
class Client < Net::HTTP
  include Tagged
end
class Net::HTTP
  extend Tagged
end
p Net::HTTP.tag, Client.instance_methods(false)
