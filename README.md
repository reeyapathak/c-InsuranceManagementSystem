# Insurance Management System for Government Hospitals

A console-based **Hospital Insurance Patient & Appointment Management System**
written strictly in **C using only inbuilt (standard) libraries**

It solves this real problem in government hospitals:

> Patients who have insurance must stand in a long queue **every day** just to
> take a paper ticket for an appointment. No information about the patient,
> their insurance, or their past visits is kept anywhere, so the whole process
> becomes a daily mess.

---

## How this system solves the problem

| Problem in the current (paper) system | Solution in this program |
|---|---|
| Patient queues **every day** just to get a ticket | The patient is **registered once**. Afterwards, an appointment ticket can be **booked up to 30 days in advance**, so there is no need to queue daily. |
| No record of the patient or insurance is kept | Patient details (name, age, phone, blood group, address, **insurance provider, policy/insurance ID and expiry date**) are stored permanently in `patients.txt` and can be searched anytime by Patient ID, Policy Number, phone, or name. |
| No visit history — doctors don't know past visits | **Patient History** shows every appointment/ticket and every insurance claim of that patient: the full record is kept digitally. |
| A chaotic physical token line at the desk | Every booking gets a **Token Number (per doctor, per day)** plus a date and time slot. The desk can view the day's **token queue doctor-wise** instead of managing a physical line. |
| Duplicate tickets / repeated entries for the same patient | The program **blocks a duplicate booking** (same patient, same date, same department) and warns if the same insurance policy number is already registered. |
| Expired insurance discovered only at billing time | Insurance expiry is checked at registration, at booking, and in a dedicated **Insurance Expiry Report** (expired / expiring within 30 days). |
| No track of insurance claims | Claims are filed for completed visits and tracked as **PENDING → APPROVED (with approved amount) / REJECTED**, with a summary report. |
| Senior citizens wait in the same long line | Patients aged 60+ are marked **Senior Citizen** on the ticket and `*SR` in the queue so the desk can give them priority. |

---

## Features

### 1. Patient Management
- Register a patient once, with full insurance details
  (Ayushman Bharat / PM-JAY, CGHS, ESIC, ECHS, State Government Scheme,
  Private Insurance, Self-Pay, or any custom provider)
- Search by Patient ID, Insurance/Policy Number, phone, or name (partial)
- View complete patient history (all tickets + all claims)
- Update patient / insurance details (policy number, expiry, phone, …)
- List all registered patients

### 2. Appointments / Tickets
- Book an **advance e-ticket** (up to 30 days ahead) with department,
  doctor, date, time slot and reason — a printable ticket with Ticket ID
  and Token Number is generated
- View a ticket by Ticket ID
- Cancel or **reschedule** an appointment (new token is issued for the new date)
- Mark a visit as **COMPLETED** or **NO_SHOW** (hospital desk action)
- **Daily token queue** by doctor (queue position, token, ticket, slot, patient)
- List all upcoming appointments

Departments and doctors built in (easy to edit in `main.c`):

| Department | Doctors |
|---|---|
| General Medicine | Dr. R. Sharma, Dr. S. Patel |
| Cardiology | Dr. A. Mehta, Dr. K. Nair |
| Orthopaedics | Dr. M. Verma, Dr. J. Singh |
| Paediatrics | Dr. P. Gupta, Dr. L. Rao |
| Gynaecology | Dr. N. Iyer, Dr. D. Das |
| General Surgery | Dr. V. Kumar, Dr. T. Bose |

### 3. Insurance Claims
- File a claim (claimed amount) for a **completed** visit — one claim per ticket
- Approve (with approved amount, cannot exceed the claimed amount) or reject
  a pending claim at the insurance desk
- List claims filtered by All / Pending / Approved / Rejected

### 4. Reports
- **Daily summary**: total, booked, completed, cancelled, no-show — overall
  and department-wise for any date
- **Insurance expiry report**: expired policies and policies expiring within
  the next 30 days
- **Claim summary**: pending/approved/rejected counts and amounts

### Built-in rules & validations
- Dates must be valid `YYYY-MM-DD`; bookings cannot be in the past or more
  than 30 days ahead
- Token numbers are unique per doctor per day (cancelled tokens are not
  handed to a different active patient)
- Duplicate same-day booking in the same department is blocked
- Duplicate insurance policy registration is warned about
- Expired insurance warns (and asks for confirmation) before booking
- All numeric/date/phone inputs are validated; the `|` character is not
  allowed inside text fields because it is the file-format separator

---

## Technology

- **Language:** C (C11)
- **Libraries used (inbuilt/standard library only):**
  `stdio.h`, `stdlib.h`, `string.h`, `time.h`, `ctype.h`, `limits.h`
- **Storage:** plain-text files 
