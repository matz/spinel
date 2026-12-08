require "open3"
ths = 4.times.map do |i|
  Thread.new do
    s = +""
    20.times do |j|
      out, st = Open3.capture2e("echo", "t#{i}-#{j}")
      200.times { s = s + "x" * 50; s = +"" if s.size > 5000 }
      $stderr.print("") if j % 7 == 0
      raise "bad" unless out == "t#{i}-#{j}\n" && st.success?
    end
    i
  end
end
p ths.map(&:value)
