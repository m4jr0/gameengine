" Copyright 2026 m4jr0. All Rights Reserved.
" Use of this source code is governed by the MIT
" license that can be found in the LICENSE file.

if exists("b:current_syntax")
  finish
endif

syn case match
syn keyword prismKeyword namespace import extern enum struct property
syn match prismKeyword /\%(\<extern\s\+\)\@<=\(type\|const\)\>/
syn match prismKeyword /\<constructor\>\ze\s*(/
syn keyword prismPrimitive bool s8 s16 s32 s64 u8 u16 u32 u64 f32 f64
syn keyword prismBoolean true false
syn match prismType /\<[A-Z][A-Za-z_0-9]*\>/
syn match prismAnnotation /@\s*[A-Za-z_][A-Za-z_0-9]*/
syn match prismDelimiter /[{},.;:()<>]/
syn match prismNumber /\%([A-Za-z_0-9]\)\@<!-\?\%(0[xX][0-9a-fA-F]\+\|\%([0-9]\+\%(\.[0-9]*\)\?\|\.[0-9]\+\)\%([eE][+-]\?[0-9]\+\)\?\)\%([A-Za-z_0-9]\)\@!/
syn match prismConstant /\<\%([su]\%(8\|16\|32\|64\)_\%(min\|max\)\|f\%(32\|64\)_\%(min\|max\|lowest\)\|bool_\%(min\|max\)\|half_pi\|pi\|two_pi\)\>/
syn match prismOperator /[=!&|]/
syn match prismEscape /\\\%(["\\\/bfnrt]\|u[0-9a-fA-F]\{4}\)/ contained
syn region prismString start=/"/ skip=/\\./ end=/"\|$/ oneline contains=prismEscape
syn match prismComment /\/\/.*$/
syn region prismComment start=/\/\*/ end=/\*\//

hi def link prismKeyword Keyword
hi def link prismPrimitive Type
hi def link prismBoolean Boolean
hi def link prismType Type
hi def link prismAnnotation PreProc
hi def link prismNumber Number
hi def link prismConstant Constant
hi def link prismOperator Operator
hi def link prismDelimiter Delimiter
hi def link prismEscape SpecialChar
hi def link prismString String
hi def link prismComment Comment

let b:current_syntax = "prism"
