require_relative "request"
module AdgKit
  class Loader
    def self.load_file(path) = require(path)
  end
end
