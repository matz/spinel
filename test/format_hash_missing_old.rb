begin; format("%{a}"); rescue ArgumentError => e; p [:AE, e.message]; rescue KeyError => e; p [:KE, e.message]; end
