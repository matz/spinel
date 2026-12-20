require "uri"
module ArhKit
  class Link
    def host = URI("http://example.com/").host
  end
end
