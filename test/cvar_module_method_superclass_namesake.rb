module Cfg
  @@level = 1
  def level = @@level
end
class Base
  @@level = 10
  def self.base_level = @@level
end
class App < Base
  include Cfg
end
p App.new.level
p Base.base_level
