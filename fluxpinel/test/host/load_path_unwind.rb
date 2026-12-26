# A method that writes $LOAD_PATH in place and is left by a raise, a throw or a
# break, after the kernel or a require has read the list from its block. The
# kernel sees the entry written before it left (a file of its own: an
# Enumerator made earlier would hide a missed one)
k = FxKernel::Paths.new
reads = {
  list: -> { k.list },
  size: -> { $LOAD_PATH.size },
  require: -> do
    require "nofile_of_any_name"
  rescue LoadError
    nil
  end
}

reads.each do |name, read|
  $LOAD_PATH.replace(%w[a b c])
  begin
    $LOAD_PATH.map! { |x| read.call if x == "a"; raise "boom" if x == "b"; x + "r" }
  rescue => e
    p [name, e.message]
  end
  p k.list, $LOAD_PATH

  $LOAD_PATH.replace(%w[a b c])
  catch(:out) { $LOAD_PATH.map! { |x| read.call if x == "a"; throw :out if x == "b"; x + "t" } }
  p k.list, $LOAD_PATH

  $LOAD_PATH.replace(%w[a b c])
  p $LOAD_PATH.map! { |x| read.call if x == "a"; break name if x == "b"; x + "k" }
  p k.list, $LOAD_PATH
end

# last, as the kernel then looks at the list at each call
$LOAD_PATH.replace(%w[a b c])
left = Fiber.new { $LOAD_PATH.map! { |x| k.list if x == "a"; Fiber.yield if x == "b"; x + "f" } }
left.resume
p k.list, $LOAD_PATH
