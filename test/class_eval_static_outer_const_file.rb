# A string class_eval in a loop over a list constant that a file required
# ahead writes in the module around the class.
require_relative "class_eval_static_outer_const_file/methods"
require_relative "class_eval_static_outer_const_file/conn"

module Web
  class << self
    NAMES.each do |m|
      class_eval "def #{m} = Conn.new.#{m}"
    end
  end
end

p Web.get, Web.head
p Web::Conn.new.get, Web::Conn.new.head
p Web::Conn.instance_methods(false).sort
p Web::Conn.instance_method(:get).source_location[1]
