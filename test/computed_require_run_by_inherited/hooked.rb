puts "hooked loads"
module Hooked
  def self.included(base) = base.extend(Api)
  module Api
    def api = [:api, name]
  end
end
