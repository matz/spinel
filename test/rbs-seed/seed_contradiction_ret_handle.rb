# A contradicted RETURN-type seed naming a runtime handle class: an Array body
# under a `-> Thread?` seed returned an sp_PolyArray * from a function typed
# sp_thread *, which only the C compiler reported. A Thread, a Fiber, a Random
# and an IO are each a handle no conversion makes another value, so spinel
# refuses the contradiction as it does for a String or an Integer return.
# spinel: rbs-seed-contradicted-return
class ScrhWidget
  def run_job(args)
    return if args.nil?
    [nil].each do |_t|
      puts args.to_s
    end
  end

  def fiber_job = [1]
  def random_job = "seed"
  def io_job = 3
end

p ScrhWidget.new.run_job(1)
p ScrhWidget.new.fiber_job
p ScrhWidget.new.random_job
p ScrhWidget.new.io_job
