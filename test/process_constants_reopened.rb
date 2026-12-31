module Process
  EXTRA = 7
  WNOHANG = 123
end
names = Process.constants(false)
p names.include?(:EXTRA), names.include?(:CLOCK_MONOTONIC)
p names.count(:WNOHANG)

module App
  module Process
    LOCAL = 1
  end
end
p App::Process.constants

def add(n)
  Process.const_set(n, 1)
end
add("SPINEL_MARK")
p Process.constants.include?(:SPINEL_MARK)

# a private or removed constant of the program's is not listed
module Process
  WUNTRACED = 9
  private_constant :WUNTRACED
  CLOCK_REALTIME = 5
end
p Process.constants(false).include?(:WUNTRACED)
p Process.constants(false).include?(:CLOCK_REALTIME)
