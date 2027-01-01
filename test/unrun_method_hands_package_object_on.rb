# A method nothing calls still tells what a reached one's parameter may hold:
# the package's methods that value has are part of the program.
require "logger"

class App
  def initialize(log: nil) = @log = log
  def run = (@log&.info("run"); 1)
  def self.verbose = new(log: Logger.new($stderr))
end
p App.new.run
