# A multiple assignment whose value is a call of a method nothing defines:
# the refusal names the call, as a plain call of it is named, not the
# assignment it feeds, which used to be "unsupported multiple assignment".
module Runner
  def self.go = 1
end
stdin, out, thr = Runner.popen2e("cat")
p [stdin, out, thr]
