# A removed class variable used as a String Hash literal key must still be
# read before evaluating the value expression so NameError fires before any
# side effect in the value runs.

class RemovedCvarKey
  @@k = "hello".dup

  def self.run
    remove_class_variable(:@@k)
    ran = false
    begin
      _h = { @@k => (ran = true; "val") }
    rescue NameError
      puts "raised ran=#{ran}"
    end
  end
end

RemovedCvarKey.run
