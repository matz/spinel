module AglKit
  class Worker < Base
    include Helper
    def run = shout("run #{VERSION}")
  end
end
