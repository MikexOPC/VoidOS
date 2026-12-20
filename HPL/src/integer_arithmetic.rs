// ====== add_checked ====== //
pub fn add_checked(left: i128, right: i128) -> Option<i128> {
    match (i64::try_from(left), i64::try_from(right)) {
        (Ok(narrow_left), Ok(narrow_right)) => narrow_left
            .checked_add(narrow_right)
            .map(i128::from)
            .or_else(|| left.checked_add(right)),
        _ => left.checked_add(right),
    }
}

// ====== subtract_checked ====== //
pub fn subtract_checked(left: i128, right: i128) -> Option<i128> {
    match (i64::try_from(left), i64::try_from(right)) {
        (Ok(narrow_left), Ok(narrow_right)) => narrow_left
            .checked_sub(narrow_right)
            .map(i128::from)
            .or_else(|| left.checked_sub(right)),
        _ => left.checked_sub(right),
    }
}

// ====== multiply_checked ====== //
pub fn multiply_checked(left: i128, right: i128) -> Option<i128> {
    match (i64::try_from(left), i64::try_from(right)) {
        (Ok(narrow_left), Ok(narrow_right)) => narrow_left
            .checked_mul(narrow_right)
            .map(i128::from)
            .or_else(|| left.checked_mul(right)),
        _ => left.checked_mul(right),
    }
}

// ====== divide_checked ====== //
pub fn divide_checked(left: i128, right: i128) -> Option<i128> {
    match (i64::try_from(left), i64::try_from(right)) {
        (Ok(narrow_left), Ok(narrow_right)) => narrow_left
            .checked_div(narrow_right)
            .map(i128::from)
            .or_else(|| left.checked_div(right)),
        _ => left.checked_div(right),
    }
}
