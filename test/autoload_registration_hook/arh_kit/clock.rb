require "time"
require_relative "proxy"
module ArhKit
  class Clock
    def year = Time.parse("2020-01-02 03:04:05 UTC").year
  end
end
