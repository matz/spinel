module Process
  def self.wait2(pid) = [pid, "custom"]
  def self.waitpid2(pid) = [pid, :other]
end

pid, status = Process.wait2(7)
p pid, status
pair = Process.waitpid2(8)
n, result = pair
p n, result
