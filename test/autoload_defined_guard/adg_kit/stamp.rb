require "date"
module AdgKit
  module Stamp
    def self.year = DateTime.rfc822("Sat, 3 Feb 2001 04:05:06 +0700").year
  end
end
