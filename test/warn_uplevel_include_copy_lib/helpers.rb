# A module of a required file, included into a class: the class's copy
# of the method counts its caller's frame as the module's def does.
class Req
  module Helpers
    def old_api
      warn "old_api is deprecated", uplevel: 1
      :req
    end
  end
  include Helpers
end
