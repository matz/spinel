# required after the entry file wrote the constants it reads
class DmcnLate
  DMCN_EARLY.each { |n| define_method(n) { "late #{n}" } }
  define_method(DMCN_EARLY_ONE) { 99 }
end
